#include <nds.h>
#include <cstdlib>
#include <ctime>
#include <stdio.h>

namespace
{
    constexpr int BoardWidth = 10;
    constexpr int BoardHeight = 20;
    constexpr int ShapeSize = 4;
    constexpr int ShapeCount = 7;
    constexpr int BoardTileX = 11;
    constexpr int BoardTileY = 2;
    constexpr int TileSize = 8;
    constexpr int BlockTile = 3;

    const char Shapes[ShapeCount][ShapeSize][ShapeSize + 1] = {
        {"....", "####", "....", "...."},
        {"#...", "###.", "....", "...."},
        {"..#.", "###.", "....", "...."},
        {".##.", ".##.", "....", "...."},
        {".##.", "##..", "....", "...."},
        {".#..", "###.", "....", "...."},
        {"##..", ".##.", "....", "...."},
    };

    struct Piece
    {
        char cells[ShapeSize][ShapeSize];
        int x;
        int y;
        int type;
    };

    class Renderer
    {
    public:
        Renderer()
        {
            videoSetMode(MODE_0_2D);
            vramSetBankA(VRAM_A_MAIN_BG);
            vramSetBankB(VRAM_B_MAIN_SPRITE);
            lcdMainOnTop();
            consoleDemoInit();

            const int background = bgInit(0, BgType_Text8bpp, BgSize_T_256x256, 31, 0);
            map = bgGetMapPtr(background);
            u16 *tiles = bgGetGfxPtr(background);
            oamInit(&oamMain, SpriteMapping_1D_32, false);

            BG_PALETTE[0] = RGB15(3, 4, 8);
            BG_PALETTE[1] = RGB15(4, 5, 9);
            BG_PALETTE[2] = RGB15(7, 8, 13);
            BG_PALETTE[3] = RGB15(11, 14, 20);
            BG_PALETTE[4] = RGB15(18, 21, 27);
            const u16 colors[ShapeCount][3] = {
                {RGB15(0, 12, 16), RGB15(0, 24, 28), RGB15(18, 31, 31)},
                {RGB15(2, 4, 15), RGB15(4, 10, 28), RGB15(16, 21, 31)},
                {RGB15(17, 7, 0), RGB15(31, 16, 0), RGB15(31, 25, 14)},
                {RGB15(16, 13, 0), RGB15(31, 27, 0), RGB15(31, 31, 17)},
                {RGB15(2, 14, 3), RGB15(4, 27, 7), RGB15(18, 31, 18)},
                {RGB15(10, 2, 15), RGB15(21, 7, 28), RGB15(29, 19, 31)},
                {RGB15(16, 2, 2), RGB15(29, 5, 5), RGB15(31, 18, 18)},
            };
            for (int type = 0; type < ShapeCount; ++type)
            {
                for (int shade = 0; shade < 3; ++shade)
                {
                    BG_PALETTE[5 + type * 3 + shade] = colors[type][shade];
                }
            }
            for (int i = 0; i < 5 + ShapeCount * 3; ++i)
            {
                SPRITE_PALETTE[i] = BG_PALETTE[i];
            }

            for (int tile = 0; tile < BlockTile + ShapeCount; ++tile)
            {
                for (int y = 0; y < TileSize; ++y)
                {
                    for (int x = 0; x < TileSize; x += 2)
                    {
                        const u8 left = tilePixel(tile, x, y);
                        const u8 right = tilePixel(tile, x + 1, y);
                        const u16 pixels = left | (right << 8);
                        tiles[tile * 32 + y * 4 + x / 2] = pixels;
                        if (tile >= BlockTile)
                        {
                            SPRITE_GFX[(tile - BlockTile) * 32 + y * 4 + x / 2] = pixels;
                        }
                    }
                }
            }

            for (int i = 0; i < 32 * 32; ++i)
            {
                map[i] = 0;
            }
            for (int y = -1; y <= BoardHeight; ++y)
            {
                for (int x = -1; x <= BoardWidth; ++x)
                {
                    map[(BoardTileY + y) * 32 + BoardTileX + x] = 2;
                }
            }
        }

        void draw(const u8 board[BoardHeight][BoardWidth], const Piece &piece,
                  bool gameOver, int score, int lines)
        {
            for (int y = 0; y < BoardHeight; ++y)
            {
                for (int x = 0; x < BoardWidth; ++x)
                {
                    const u8 cell = board[y][x];
                    map[(BoardTileY + y) * 32 + BoardTileX + x] =
                        cell ? BlockTile + cell - 1 : 1;
                }
            }

            int sprite = 0;
            if (!gameOver)
            {
                for (int y = 0; y < ShapeSize; ++y)
                {
                    for (int x = 0; x < ShapeSize; ++x)
                    {
                        if (piece.cells[y][x] == '#')
                        {
                            oamSet(&oamMain, sprite++,
                                   (BoardTileX + piece.x + x) * TileSize,
                                   (BoardTileY + piece.y + y) * TileSize,
                                   0, 0, SpriteSize_8x8, SpriteColorFormat_256Color,
                                   SPRITE_GFX + piece.type * 32, -1,
                                   false, false, false, false, false);
                        }
                    }
                }
            }
            while (sprite < 4)
            {
                oamSetHidden(&oamMain, sprite++, true);
            }
            oamUpdate(&oamMain);

            consoleClear();
            iprintf("KLAXYTRIS\n\nScore: %d\nLines: %d\n\n", score, lines);
            if (gameOver)
            {
                iprintf("Game over - START to play again\n");
            }
            else
            {
                iprintf("D-pad: move/down\nA: rotate   B: hard drop\n");
            }
        }

    private:
        u16 *map;

        static u8 tilePixel(int tile, int x, int y)
        {
            if (tile == 0)
            {
                return 0;
            }
            if (tile == 1)
            {
                return x == 0 || y == 0 ? 1 : 2;
            }
            if (tile == 2)
            {
                return x == 0 || y == 0 ? 4 : 3;
            }
            const int base = 5 + (tile - BlockTile) * 3;
            if (x == 0 || y == 0)
            {
                return base + 2;
            }
            if (x == TileSize - 1 || y == TileSize - 1)
            {
                return base;
            }
            return base + 1;
        }
    };

    class Game
    {
    public:
        Game()
        {
            reset();
        }

        void reset()
        {
            for (int y = 0; y < BoardHeight; ++y)
            {
                for (int x = 0; x < BoardWidth; ++x)
                {
                    board[y][x] = 0;
                }
            }

            score = 0;
            lines = 0;
            gameOver = false;
            gravityFrames = 0;
            spawnPiece();
        }

        bool move(int dx)
        {
            if (fits(piece.x + dx, piece.y, piece.cells))
            {
                piece.x += dx;
                return true;
            }
            return false;
        }

        bool rotate()
        {
            char rotated[ShapeSize][ShapeSize];
            for (int y = 0; y < ShapeSize; ++y)
            {
                for (int x = 0; x < ShapeSize; ++x)
                {
                    rotated[x][ShapeSize - 1 - y] = piece.cells[y][x];
                }
            }

            if (fits(piece.x, piece.y, rotated))
            {
                for (int y = 0; y < ShapeSize; ++y)
                {
                    for (int x = 0; x < ShapeSize; ++x)
                    {
                        piece.cells[y][x] = rotated[y][x];
                    }
                }
                return true;
            }
            return false;
        }

        bool drop()
        {
            while (fits(piece.x, piece.y + 1, piece.cells))
            {
                ++piece.y;
            }
            lockPiece();
            return true;
        }

        bool tick()
        {
            if (gameOver)
            {
                return false;
            }

            ++gravityFrames;
            const int interval = lines < 30 ? 30 - lines : 6;
            if (gravityFrames >= interval)
            {
                gravityFrames = 0;
                return stepDown();
            }
            return false;
        }

        bool stepDown()
        {
            if (fits(piece.x, piece.y + 1, piece.cells))
            {
                ++piece.y;
            }
            else
            {
                lockPiece();
            }
            return true;
        }

        bool isGameOver() const
        {
            return gameOver;
        }

        void draw(Renderer &renderer) const
        {
            renderer.draw(board, piece, gameOver, score, lines);
        }

    private:
        u8 board[BoardHeight][BoardWidth];
        Piece piece;
        int score;
        int lines;
        int gravityFrames;
        bool gameOver;

        bool fits(int x, int y, const char cells[ShapeSize][ShapeSize]) const
        {
            for (int py = 0; py < ShapeSize; ++py)
            {
                for (int px = 0; px < ShapeSize; ++px)
                {
                    if (cells[py][px] != '#')
                    {
                        continue;
                    }

                    const int boardX = x + px;
                    const int boardY = y + py;
                    if (boardX < 0 || boardX >= BoardWidth ||
                        boardY < 0 || boardY >= BoardHeight ||
                        board[boardY][boardX])
                    {
                        return false;
                    }
                }
            }
            return true;
        }

        void spawnPiece()
        {
            const int type = std::rand() % ShapeCount;
            piece.type = type;
            for (int y = 0; y < ShapeSize; ++y)
            {
                for (int x = 0; x < ShapeSize; ++x)
                {
                    piece.cells[y][x] = Shapes[type][y][x];
                }
            }
            piece.x = 3;
            piece.y = 0;
            if (!fits(piece.x, piece.y, piece.cells))
            {
                gameOver = true;
            }
        }

        void lockPiece()
        {
            for (int y = 0; y < ShapeSize; ++y)
            {
                for (int x = 0; x < ShapeSize; ++x)
                {
                    if (piece.cells[y][x] == '#')
                    {
                        board[piece.y + y][piece.x + x] = piece.type + 1;
                    }
                }
            }

            clearLines();
            spawnPiece();
        }

        void clearLines()
        {
            int cleared = 0;
            for (int y = BoardHeight - 1; y >= 0; --y)
            {
                bool full = true;
                for (int x = 0; x < BoardWidth; ++x)
                {
                    if (!board[y][x])
                    {
                        full = false;
                        break;
                    }
                }

                if (!full)
                {
                    continue;
                }

                ++cleared;
                for (int row = y; row > 0; --row)
                {
                    for (int x = 0; x < BoardWidth; ++x)
                    {
                        board[row][x] = board[row - 1][x];
                    }
                }
                for (int x = 0; x < BoardWidth; ++x)
                {
                    board[0][x] = 0;
                }
                ++y;
            }

            if (cleared > 0)
            {
                static const int points[] = {0, 100, 300, 500, 800};
                score += points[cleared];
                lines += cleared;
            }
        }
    };
} // namespace

int main()
{
    std::srand(static_cast<unsigned int>(std::time(nullptr)));
    keysSetRepeat(18, 5);

    Renderer renderer;
    Game game;
    swiWaitForVBlank();
    game.draw(renderer);
    while (pmMainLoop())
    {
        swiWaitForVBlank();
        scanKeys();

        const int pressed = keysDown();
        const int repeated = keysDownRepeat();
        bool changed = false;
        if (game.isGameOver())
        {
            if (pressed & KEY_START)
            {
                game.reset();
                changed = true;
            }
        }
        else
        {
            if (repeated & KEY_LEFT)
            {
                changed |= game.move(-1);
            }
            if (repeated & KEY_RIGHT)
            {
                changed |= game.move(1);
            }
            if (repeated & KEY_DOWN)
            {
                changed |= game.stepDown();
            }
            if (pressed & KEY_A)
            {
                changed |= game.rotate();
            }
            if (pressed & KEY_B)
            {
                changed |= game.drop();
            }
            changed |= game.tick();
        }

        if (changed)
        {
            game.draw(renderer);
        }
    }

    return 0;
}
