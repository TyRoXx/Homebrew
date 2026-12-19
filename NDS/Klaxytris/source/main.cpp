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
        // line
        {{"....", "####", "....", "...."}},
        // L-shaped
        {{"#...", "###.", "....", "...."}},
        // J-shaped
        {{"..#.", "###.", "....", "...."}},
        // O-shaped
        {{".##.", ".##.", "....", "...."}},
        // S-shaped
        {{".##.", "##..", "....", "...."}},
        // T-shaped
        {{".#..", "###.", "....", "...."}},
        // Z-shaped
        {{"##..", ".##.", "....", "...."}},
    }};

    struct Piece
    {
        Shape cells;
        int x;
        int y;
        int type;
    };

    class Progression
    {
    public:
        void pieceSpawned()
        {
            ++_piecesSpawned;
            updateLevel();
        }

        void lineCleared()
        {
            ++_linesCleared;
            _score += ScorePerLineCleared;
            _experience += ExperienceForLineCleared;
            updateLevel();
        }

        int getPiecesSpawned() const
        {
            return _piecesSpawned;
        }

        int getScore() const
        {
            return _score;
        }

        int getLinesCleared() const
        {
            return _linesCleared;
        }

        int getLevel() const
        {
            return _level;
        }

        int getExperience() const
        {
            return _experience;
        }

        int getExperienceForNextLevel() const
        {
            // Levels take longer and longer so that the speed of gravity won't kill the player too quickly.
            return ExperienceForLineCleared * (3 + _level);
        }

        static int getGravityIntervalForLevel(int level)
        {
            return std::max(6, 31 - level);
        }

    private:
        static constexpr int ScorePerLineCleared = 100;
        static constexpr int ExperienceForLineCleared = 1;

        int _piecesSpawned = 0;
        int _linesCleared = 0;
        int _score = 0;
        int _level = 1;
        int _experience = 0;

        void updateLevel()
        {
            while (_experience >= getExperienceForNextLevel())
            {
                _experience -= getExperienceForNextLevel();
                ++_level;
            }
        }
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
            _bottomConsole = consoleDemoInit();

            const int background = bgInit(BackgroundLayer, BgType_Text8bpp, BgSize_T_256x256,
                                          BackgroundMapBase, BackgroundTileBase);
            // Keep palette RAM and VRAM accesses as halfwords; byte writes are unsupported.
            _map = bgGetMapPtr(background);
            volatile u16 *const tiles = bgGetGfxPtr(background);
            volatile u16 *const spriteGfx = SPRITE_GFX;
            volatile u16 *const bgPalette = BG_PALETTE;
            volatile u16 *const spritePalette = SPRITE_PALETTE;
            oamInit(&oamMain, SpriteMapping_1D_32, false);

            consoleInit(&_topConsole, ScoreLayer, BgType_Text4bpp, BgSize_T_256x256,
                        ScoreMapBase, ScoreTileBase, true, true);
            bgSetPriority(background, 1);
            bgSetPriority(_topConsole.bgId, 0);

            bgPalette[BackdropColor] = RGB15(3, 4, 8);
            bgPalette[GridLineColor] = RGB15(4, 5, 9);
            bgPalette[GridFillColor] = RGB15(7, 8, 13);
            bgPalette[BorderFillColor] = RGB15(11, 14, 20);
            bgPalette[BorderHighlightColor] = RGB15(18, 21, 27);
            bgPalette[ConsoleTextColor] = RGB15(31, 31, 31);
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
                    bgPalette[BlockColorBase + type * ShadesPerBlock + shade] = colors[type][shade];
                }
            }
            for (int i = 0; i < BlockColorBase + ShapeCount * ShadesPerBlock; ++i)
            {
                spritePalette[i] = bgPalette[i];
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
                            spriteGfx[(tile - BlockTile) * WordsPerTile +
                                      y * WordsPerTileRow + x / PixelsPerWord] = pixels;
                        }
                    }
                }
            }

            for (int i = 0; i < MapWidth * MapHeight; ++i)
            {
                _map[i] = BackgroundTile;
            }
            for (int y = -1 + InvisibleRows; y <= BoardHeight; ++y)
            {
                for (int x = -1; x <= BoardWidth; ++x)
                {
                    _map[(BoardTileY + y - InvisibleRows) * MapWidth + BoardTileX + x] = BorderTile;
                }
            }
        }

        void draw(const Board &board, const Piece &piece,
                  bool gameOver, int score, int level, int lines, int fps,
                  int experiencePercent, int piecesSpawned)
        {
            for (int y = InvisibleRows; y < BoardHeight; ++y)
            {
                for (int x = 0; x < BoardWidth; ++x)
                {
                    const u8 cell = board[y][x];
                    _map[(BoardTileY + y - InvisibleRows) * MapWidth + BoardTileX + x] =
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

            consoleSelect(&_topConsole);
            consoleClear();
            iprintf("\nSCORE\n %6d\n", score);
            iprintf("\nLEVEL\n %6d\n", level);
            iprintf("\nEXP\n    %2d%%\n", experiencePercent);

            consoleSelect(_bottomConsole);
            consoleClear();
            iprintf("KLAXYTRIS\n\nLines cleared: %d\n", lines);
            iprintf("Pieces spawned: %d\n\n", piecesSpawned);
            if (gameOver)
            {
                iprintf("Game over - START to play again\n");
            }
            else
            {
                iprintf("D-pad: move/down\nA: rotate   B: rotate CCW\n");
            }
            drawFps(fps);
        }

    private:
        volatile u16 *_map;
        PrintConsole _topConsole;
        PrintConsole *_bottomConsole;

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

        void drawFps(int fps)
        {
            consoleSelect(_bottomConsole);
            iprintf("\x1b[23;0HFPS: %d", fps);
        }
    };

    class Game
    {
    public:
        Game()
            : _board{}, _piece{}, _gravityFrames(0), _isGameOver(false)
        {
            spawnPiece();
        }

        bool move(int dx)
        {
            if (fits(_piece.x + dx, _piece.y, _piece.cells))
            {
                _piece.x += dx;
                return true;
            }
            return false;
        }

        bool rotate(const RotateDirection direction)
        {
            const Shape rotated = rotateShape(_piece.cells, direction);
            // AI generated wall kick data
            static const std::array<std::array<int, 2>, 9> kicks = {{{0, 0}, {-1, 0}, {1, 0}, {-2, 0}, {2, 0}, {0, -1}, {-1, -1}, {1, -1}, {0, -2}}};

            for (const auto &kick : kicks)
            {
                const int x = _piece.x + kick[0];
                const int y = _piece.y + kick[1];
                if (fits(x, y, rotated))
                {
                    _piece.x = x;
                    _piece.y = y;
                    _piece.cells = rotated;
                    return true;
                }
            }
            return false;
        }

        bool tick()
        {
            if (_isGameOver)
            {
                return false;
            }

            ++_gravityFrames;
            const int interval = Progression::getGravityIntervalForLevel(_progression.getLevel());
            if (_gravityFrames >= interval)
            {
                _gravityFrames -= interval;
                return stepDown();
            }
            return false;
        }

        bool stepDown()
        {
            if (fits(_piece.x, _piece.y + 1, _piece.cells))
            {
                ++_piece.y;
            }
            else
            {
                lockPiece();
            }
            return true;
        }

        bool isGameOver() const
        {
            return _isGameOver;
        }

        void draw(Renderer &renderer, int fps) const
        {
            const int experiencePercent = _progression.getExperience() * 100 / _progression.getExperienceForNextLevel();
            renderer.draw(_board, _piece, _isGameOver, _progression.getScore(), _progression.getLevel(), _progression.getLinesCleared(), fps, experiencePercent, _progression.getPiecesSpawned());
        }

    private:
        Board _board;
        Piece _piece;
        int _gravityFrames;
        bool _isGameOver;
        Progression _progression;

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
                        _board[boardY][boardX])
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
            _piece.type = type;
            int shapeOffsetY = ShapeSize;
            int shapeWidth = 0;
            int shapeHeight = 0;
            for (int y = 0; y < ShapeSize; ++y)
            {
                for (int x = 0; x < ShapeSize; ++x)
                {
                    _piece.cells[y][x] = Shapes[type][y][x];
                    if (_piece.cells[y][x] == '#')
                    {
                        shapeWidth = std::max(shapeWidth, x + 1);
                        shapeHeight = std::max(shapeHeight, y + 1);
                        shapeOffsetY = std::min(shapeOffsetY, y);
                    }
                }
            }
            _piece.x = (BoardWidth - shapeWidth) / 2;
            for (int y = InvisibleRows - shapeOffsetY; y >= 0; --y)
            {
                _piece.y = y;
                if (fits(_piece.x, _piece.y, _piece.cells))
                {
                    _progression.pieceSpawned();
                    return;
                }
            }
            _isGameOver = true;
        }

        void lockPiece()
        {
            for (int y = 0; y < ShapeSize; ++y)
            {
                for (int x = 0; x < ShapeSize; ++x)
                {
                    if (_piece.cells[y][x] == '#')
                    {
                        _board[_piece.y + y][_piece.x + x] = _piece.type + FirstBlockCell;
                    }
                }
            }

            clearLines();
            spawnPiece();
        }

        void clearLines()
        {
            for (int y = BoardHeight - 1; y >= 0; --y)
            {
                bool full = true;
                for (int x = 0; x < BoardWidth; ++x)
                {
                    if (!_board[y][x])
                    {
                        full = false;
                        break;
                    }
                }

                if (!full)
                {
                    continue;
                }

                _progression.lineCleared();
                for (int row = y; row > 0; --row)
                {
                    _board[row] = _board[row - 1];
                }
                _board[0].fill(EmptyCell);
                ++y;
            }
        }
    };
} // namespace

class FpsCounter
{
public:
    FpsCounter()
        : _frames(0), _fps(0)
    {
        cpuStartTiming(0);
    }

    bool tick()
    {
        ++_frames;
        const u32 elapsed = cpuGetTiming();
        if (elapsed < BUS_CLOCK)
        {
            return false;
        }

        const int previousFps = _fps;
        _fps = static_cast<int>((static_cast<u64>(_frames) * BUS_CLOCK) / elapsed);
        _frames = 0;
        cpuStartTiming(0);
        return (previousFps != _fps);
    }

    int getLastSecondFps() const
    {
        return _fps;
    }

private:
    u32 _frames;
    int _fps;
};

int main()
{
    std::srand(static_cast<unsigned int>(std::time(nullptr)));
    keysSetRepeat(14, 5);

    Renderer renderer;
    Game game;
    FpsCounter fpsCounter;
    swiWaitForVBlank();
    game.draw(renderer, fpsCounter.getLastSecondFps());
    while (pmMainLoop())
    {
        swiWaitForVBlank();
        scanKeys();

        const int pressed = keysDown();
        const int repeated = keysDownRepeat();
        bool hasGameStateChanged = fpsCounter.tick();
        if (game.isGameOver())
        {
            if (pressed & KEY_START)
            {
                game = Game();
                hasGameStateChanged = true;
            }
        }
        else
        {
            if (repeated & KEY_LEFT)
            {
                hasGameStateChanged |= game.move(-1);
            }
            if (repeated & KEY_RIGHT)
            {
                hasGameStateChanged |= game.move(1);
            }
            if (repeated & KEY_DOWN)
            {
                hasGameStateChanged |= game.stepDown();
            }
            if (pressed & KEY_A)
            {
                hasGameStateChanged |= game.rotate(RotateDirection::Clockwise);
            }
            if (pressed & KEY_B)
            {
                hasGameStateChanged |= game.rotate(RotateDirection::CounterClockwise);
            }
            hasGameStateChanged |= game.tick();
        }

        if (hasGameStateChanged)
        {
            game.draw(renderer, fpsCounter.getLastSecondFps());
        }
    }

    return 0;
}
