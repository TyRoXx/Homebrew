#include <nds.h>
#include <array>
#include <cstdlib>
#include <ctime>
#include <stdio.h>

namespace
{
    constexpr int BoardWidth = 10;
    constexpr int BoardHeight = 27;
    constexpr int InvisibleRows = 4;
    constexpr int ShapeSize = 4;
    constexpr int ShapeCount = 7;
    constexpr int BoardTileX = 11;
    constexpr int BoardTileY = 0;
    constexpr int TileSize = 8;
    constexpr int MapWidth = 32;
    constexpr int MapHeight = 32;
    constexpr int BackgroundLayer = 0;
    constexpr int ScoreLayer = 1;
    constexpr int BackgroundMapBase = 31;
    constexpr int BackgroundTileBase = 0;
    constexpr int ScoreMapBase = 30;
    constexpr int ScoreTileBase = 1;
    constexpr int PixelsPerWord = sizeof(u16) / sizeof(u8);
    constexpr int BitsPerPixel = 8;
    constexpr int WordsPerTileRow = TileSize / PixelsPerWord;
    constexpr int WordsPerTile = TileSize * WordsPerTileRow;
    constexpr int BlocksPerPiece = 4;
    constexpr int SpritePriority = 0;
    constexpr int SpritePalette = 0;
    constexpr int NoAffineTransform = -1;

    constexpr u8 EmptyCell = 0;
    constexpr int FirstBlockCell = 1;
    constexpr int BackgroundTile = 0;
    constexpr int EmptyTile = 1;
    constexpr int BorderTile = 2;
    constexpr int BlockTile = 3;
    constexpr int BackdropColor = 0;
    constexpr int GridLineColor = 1;
    constexpr int GridFillColor = 2;
    constexpr int BorderFillColor = 3;
    constexpr int BorderHighlightColor = 4;
    constexpr int BlockColorBase = 32;
    constexpr int ConsoleTextColor = 15;
    constexpr int ShadowShade = 0;
    constexpr int FillShade = 1;
    constexpr int HighlightShade = 2;
    constexpr int ShadesPerBlock = 3;

    enum class RotateDirection
    {
        Clockwise,
        CounterClockwise
    };

    using Shape = std::array<std::array<char, ShapeSize>, ShapeSize>;

    Shape rotateShape(const Shape &shape, const RotateDirection direction)
    {
        int actualWidth = 0;
        int actualHeight = 0;
        Shape result{};
        for (int y = 0; y < ShapeSize; ++y)
        {
            for (int x = 0; x < ShapeSize; ++x)
            {
                if (shape[y][x] != '.')
                {
                    actualWidth = std::max(actualWidth, x + 1);
                    actualHeight = std::max(actualHeight, y + 1);
                }
                result[y][x] = '.';
            }
        }
        int rotationSize = std::max(actualWidth, actualHeight);
        for (int y = 0; y < rotationSize; ++y)
        {
            for (int x = 0; x < rotationSize; ++x)
            {
                if (direction == RotateDirection::Clockwise)
                {
                    result[y][x] = shape[rotationSize - x - 1][y];
                }
                else
                {
                    result[y][x] = shape[x][rotationSize - y - 1];
                }
            }
        }
        return result;
    }

    using Board = std::array<std::array<u8, BoardWidth>, BoardHeight>;

    const std::array<std::array<const char *, ShapeSize>, ShapeCount> Shapes = {{
        {{"....", "####", "....", "...."}},
        {{"#...", "###.", "....", "...."}},
        {{"..#.", "###.", "....", "...."}},
        {{".##.", ".##.", "....", "...."}},
        {{".##.", "##..", "....", "...."}},
        {{".#..", "###.", "....", "...."}},
        {{"##..", ".##.", "....", "...."}},
    }};

    struct Piece
    {
        Shape cells;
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
            bottomConsole = consoleDemoInit();

            const int background = bgInit(BackgroundLayer, BgType_Text8bpp, BgSize_T_256x256,
                                          BackgroundMapBase, BackgroundTileBase);
            map = bgGetMapPtr(background);
            u16 *tiles = bgGetGfxPtr(background);
            oamInit(&oamMain, SpriteMapping_1D_32, false);

            consoleInit(&topConsole, ScoreLayer, BgType_Text4bpp, BgSize_T_256x256,
                        ScoreMapBase, ScoreTileBase, true, true);
            bgSetPriority(background, 1);
            bgSetPriority(topConsole.bgId, 0);

            BG_PALETTE[BackdropColor] = RGB15(3, 4, 8);
            BG_PALETTE[GridLineColor] = RGB15(4, 5, 9);
            BG_PALETTE[GridFillColor] = RGB15(7, 8, 13);
            BG_PALETTE[BorderFillColor] = RGB15(11, 14, 20);
            BG_PALETTE[BorderHighlightColor] = RGB15(18, 21, 27);
            BG_PALETTE[ConsoleTextColor] = RGB15(31, 31, 31);
            const std::array<std::array<u16, ShadesPerBlock>, ShapeCount> colors = {{
                {{RGB15(0, 12, 16), RGB15(0, 24, 28), RGB15(18, 31, 31)}},
                {{RGB15(2, 4, 15), RGB15(4, 10, 28), RGB15(16, 21, 31)}},
                {{RGB15(17, 7, 0), RGB15(31, 16, 0), RGB15(31, 25, 14)}},
                {{RGB15(16, 13, 0), RGB15(31, 27, 0), RGB15(31, 31, 17)}},
                {{RGB15(2, 14, 3), RGB15(4, 27, 7), RGB15(18, 31, 18)}},
                {{RGB15(10, 2, 15), RGB15(21, 7, 28), RGB15(29, 19, 31)}},
                {{RGB15(16, 2, 2), RGB15(29, 5, 5), RGB15(31, 18, 18)}},
            }};
            for (int type = 0; type < ShapeCount; ++type)
            {
                for (int shade = 0; shade < ShadesPerBlock; ++shade)
                {
                    BG_PALETTE[BlockColorBase + type * ShadesPerBlock + shade] = colors[type][shade];
                }
            }
            for (int i = 0; i < BlockColorBase + ShapeCount * ShadesPerBlock; ++i)
            {
                SPRITE_PALETTE[i] = BG_PALETTE[i];
            }

            for (int tile = 0; tile < BlockTile + ShapeCount; ++tile)
            {
                for (int y = 0; y < TileSize; ++y)
                {
                    for (int x = 0; x < TileSize; x += PixelsPerWord)
                    {
                        const u8 left = tilePixel(tile, x, y);
                        const u8 right = tilePixel(tile, x + 1, y);
                        const u16 pixels = left | (right << BitsPerPixel);
                        tiles[tile * WordsPerTile + y * WordsPerTileRow + x / PixelsPerWord] = pixels;
                        if (tile >= BlockTile)
                        {
                            SPRITE_GFX[(tile - BlockTile) * WordsPerTile +
                                       y * WordsPerTileRow + x / PixelsPerWord] = pixels;
                        }
                    }
                }
            }

            for (int i = 0; i < MapWidth * MapHeight; ++i)
            {
                map[i] = BackgroundTile;
            }
            for (int y = -1 + InvisibleRows; y <= BoardHeight; ++y)
            {
                for (int x = -1; x <= BoardWidth; ++x)
                {
                    map[(BoardTileY + y - InvisibleRows) * MapWidth + BoardTileX + x] = BorderTile;
                }
            }
        }

        void draw(const Board &board, const Piece &piece,
                  bool gameOver, int score, int lines)
        {
            for (int y = InvisibleRows; y < BoardHeight; ++y)
            {
                for (int x = 0; x < BoardWidth; ++x)
                {
                    const u8 cell = board[y][x];
                    map[(BoardTileY + y - InvisibleRows) * MapWidth + BoardTileX + x] =
                        cell != EmptyCell ? BlockTile + cell - FirstBlockCell : EmptyTile;
                }
            }

            int sprite = 0;
            if (!gameOver)
            {
                for (int y = 0; y < ShapeSize; ++y)
                {
                    if (piece.y + y < InvisibleRows)
                    {
                        continue;
                    }
                    for (int x = 0; x < ShapeSize; ++x)
                    {
                        if (piece.cells[y][x] == '#')
                        {
                            oamSet(&oamMain, sprite++,
                                   (BoardTileX + piece.x + x) * TileSize,
                                   (BoardTileY + piece.y - InvisibleRows + y) * TileSize,
                                   SpritePriority, SpritePalette, SpriteSize_8x8,
                                   SpriteColorFormat_256Color,
                                   SPRITE_GFX + piece.type * WordsPerTile, NoAffineTransform,
                                   false, false, false, false, false);
                        }
                    }
                }
            }
            while (sprite < BlocksPerPiece)
            {
                oamSetHidden(&oamMain, sprite++, true);
            }
            oamUpdate(&oamMain);

            consoleSelect(&topConsole);
            consoleClear();
            iprintf("SCORE\n%d\n", score);

            consoleSelect(bottomConsole);
            consoleClear();
            iprintf("KLAXYTRIS\n\nLines: %d\n\n", lines);
            if (gameOver)
            {
                iprintf("Game over - START to play again\n");
            }
            else
            {
                iprintf("D-pad: move/down\nA: rotate   B: rotate CCW\n");
            }
        }

    private:
        u16 *map;
        PrintConsole topConsole;
        PrintConsole *bottomConsole;

        static u8 tilePixel(int tile, int x, int y)
        {
            if (tile == BackgroundTile)
            {
                return BackdropColor;
            }
            if (tile == EmptyTile)
            {
                return x == 0 || y == 0 ? GridLineColor : GridFillColor;
            }
            if (tile == BorderTile)
            {
                return x == 0 || y == 0 ? BorderHighlightColor : BorderFillColor;
            }
            const int base = BlockColorBase + (tile - BlockTile) * ShadesPerBlock;
            if (x == 0 || y == 0)
            {
                return base + HighlightShade;
            }
            if (x == TileSize - 1 || y == TileSize - 1)
            {
                return base + ShadowShade;
            }
            return base + FillShade;
        }
    };

    class Game
    {
    public:
        Game()
            : board{}, piece{}, score(0), lines(0), gravityFrames(0), gameOver(false)
        {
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

        bool rotate(const RotateDirection direction)
        {
            const Shape rotated = rotateShape(piece.cells, direction);
            // AI generated wall kick data
            static const std::array<std::array<int, 2>, 9> kicks = {{{0, 0}, {-1, 0}, {1, 0}, {-2, 0}, {2, 0}, {0, -1}, {-1, -1}, {1, -1}, {0, -2}}};

            for (const auto &kick : kicks)
            {
                const int x = piece.x + kick[0];
                const int y = piece.y + kick[1];
                if (fits(x, y, rotated))
                {
                    piece.x = x;
                    piece.y = y;
                    piece.cells = rotated;
                    return true;
                }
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
        Board board;
        Piece piece;
        int score;
        int lines;
        int gravityFrames;
        bool gameOver;

        bool fits(int x, int y, const Shape &cells) const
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
            int shapeWidth = 0;
            int shapeHeight = 0;
            for (int y = 0; y < ShapeSize; ++y)
            {
                for (int x = 0; x < ShapeSize; ++x)
                {
                    piece.cells[y][x] = Shapes[type][y][x];
                    if (piece.cells[y][x] == '#')
                    {
                        shapeWidth = std::max(shapeWidth, x + 1);
                        shapeHeight = std::max(shapeHeight, y + 1);
                    }
                }
            }
            piece.x = (BoardWidth - shapeWidth) / 2;
            piece.y = InvisibleRows - shapeHeight;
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
                        board[piece.y + y][piece.x + x] = piece.type + FirstBlockCell;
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
                    board[row] = board[row - 1];
                }
                board[0].fill(EmptyCell);
                ++y;
            }

            if (cleared > 0)
            {
                static const std::array<int, BlocksPerPiece + 1> points = {0, 100, 300, 500, 800};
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
                game = Game();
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
                changed |= game.rotate(RotateDirection::Clockwise);
            }
            if (pressed & KEY_B)
            {
                changed |= game.rotate(RotateDirection::CounterClockwise);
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
