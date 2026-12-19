#include <nds.h>
#include <algorithm>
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
    constexpr int NextTileX = 25;
    constexpr int NextTileY = 3;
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
    constexpr int BorderShadowColor = 5;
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
        int minX = ShapeSize;
        int minY = ShapeSize;
        int maxX = 0;
        int maxY = 0;
        Shape result{};
        for (int y = 0; y < ShapeSize; ++y)
        {
            for (int x = 0; x < ShapeSize; ++x)
            {
                if (shape[y][x] != '.')
                {
                    minX = std::min(minX, x);
                    minY = std::min(minY, y);
                    maxX = std::max(maxX, x);
                    maxY = std::max(maxY, y);
                }
                result[y][x] = '.';
            }
        }
        const int width = maxX - minX + 1;
        const int height = maxY - minY + 1;
        if (width == 2 && height == 2)
        {
            return shape;
        }

        const int rotationSize = (width == ShapeSize || height == ShapeSize) ? ShapeSize : ShapeSize - 1;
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

        void linesCleared(int lineCount)
        {
            _linesCleared += lineCount;
            // a lot of extra points for clearing multiple lines at once
            _score += ScorePerLineCleared * lineCount * lineCount;
            _experience += ExperienceForLineCleared * lineCount;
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
            volatile u16 *const bgPalette = getBgPalette();
            oamInit(&oamMain, SpriteMapping_1D_32, false);

            consoleInit(&_topConsole, ScoreLayer, BgType_Text4bpp, BgSize_T_256x256,
                        ScoreMapBase, ScoreTileBase, true, true);
            bgSetPriority(background, 1);
            bgSetPriority(_topConsole.bgId, 0);

            bgPalette[ConsoleTextColor] = RGB15(31, 31, 31);
            updateColorSchemeForLevel(1);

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
                  int experiencePercent, int piecesSpawned, int nextShape)
        {
            updateColorSchemeForLevel(level);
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

                while (sprite < BlocksPerPiece)
                {
                    oamSetHidden(&oamMain, sprite++, true);
                }

                int previewSprite = BlocksPerPiece;
                for (int i = BlocksPerPiece; i < BlocksPerPiece * 2; ++i)
                {
                    oamSetHidden(&oamMain, i, true);
                }

                int shapeOffsetX = ShapeSize;
                int shapeOffsetY = ShapeSize;
                int shapeWidth = 0;
                int shapeHeight = 0;
                for (int y = 0; y < ShapeSize; ++y)
                {
                    for (int x = 0; x < ShapeSize; ++x)
                    {
                        if (Shapes[nextShape][y][x] == '#')
                        {
                            shapeOffsetX = std::min(shapeOffsetX, x);
                            shapeOffsetY = std::min(shapeOffsetY, y);
                            shapeWidth = std::max(shapeWidth, x + 1);
                            shapeHeight = std::max(shapeHeight, y + 1);
                        }
                    }
                }
                shapeWidth -= shapeOffsetX;
                shapeHeight -= shapeOffsetY;

                for (int y = 0; y < ShapeSize; ++y)
                {
                    for (int x = 0; x < ShapeSize; ++x)
                    {
                        if (Shapes[nextShape][y][x] == '#')
                        {
                            oamSet(&oamMain, previewSprite++,
                                   (NextTileX + (ShapeSize - shapeWidth + 1) / 2 + x - shapeOffsetX) * TileSize,
                                   (NextTileY + (ShapeSize - shapeHeight) / 2 + y - shapeOffsetY) * TileSize,
                                   SpritePriority, SpritePalette, SpriteSize_8x8,
                                   SpriteColorFormat_256Color,
                                   SPRITE_GFX + nextShape * WordsPerTile, NoAffineTransform,
                                   false, false, false, false, false);
                        }
                    }
                }
            }
            if (gameOver)
            {
                for (int i = 0; i < BlocksPerPiece * 2; ++i)
                {
                    oamSetHidden(&oamMain, i, true);
                }
            }
            oamUpdate(&oamMain);

            consoleSelect(&_topConsole);
            consoleClear();
            iprintf("\nSCORE\n %6d\n", score);
            iprintf("\x1b[2;25HNEXT");
            iprintf("\n\nLEVEL\n %6d\n", level);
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
        int _lastLevel = 0;

        volatile u16 *getBgPalette()
        {
            return BG_PALETTE;
        }

        static int normalizeHue(int hue)
        {
            hue %= 360;
            return hue < 0 ? hue + 360 : hue;
        }

        static u16 hsvToRgb15(int hue, int saturation, int value)
        {
            hue = normalizeHue(hue);
            saturation = std::max(0, std::min(31, saturation));
            value = std::max(0, std::min(31, value));

            const int sector = hue / 60;
            const int offset = hue % 60;
            const int chroma = (value * saturation) / 31;
            const int second = (chroma * offset) / 60;

            int red = 0;
            int green = 0;
            int blue = 0;
            if (sector == 0)
            {
                red = chroma;
                green = second;
            }
            else if (sector == 1)
            {
                red = chroma - second;
                green = chroma;
            }
            else if (sector == 2)
            {
                green = chroma;
                blue = second;
            }
            else if (sector == 3)
            {
                green = chroma - second;
                blue = chroma;
            }
            else if (sector == 4)
            {
                red = second;
                blue = chroma;
            }
            else
            {
                red = chroma;
                blue = chroma - second;
            }

            const int minimum = value - chroma;
            red += minimum;
            green += minimum;
            blue += minimum;
            return RGB15(red, green, blue);
        }

        void updateColorSchemeForLevel(int level)
        {
            if (_lastLevel == level)
            {
                return;
            }

            _lastLevel = level;
            volatile u16 *const bgPalette = getBgPalette();
            volatile u16 *const spritePalette = SPRITE_PALETTE;

            // A golden-angle hue step makes successive levels visibly distinct,
            // while remaining deterministic for a given level.
            const int levelIndex = std::max(0, level - 1);
            const int baseHue = normalizeHue((levelIndex % 360) * 137);

            const u16 backdropColor = hsvToRgb15(baseHue + 180, 4, 4);
            bgPalette[BackdropColor] = backdropColor;
            BG_PALETTE_SUB[BackdropColor] = backdropColor;
            bgPalette[GridLineColor] = hsvToRgb15(baseHue + 180, 6, 8);
            bgPalette[GridFillColor] = hsvToRgb15(baseHue + 180, 5, 10);
            bgPalette[BorderFillColor] = hsvToRgb15(baseHue + 20, 8, 13);
            bgPalette[BorderHighlightColor] = hsvToRgb15(baseHue + 20, 7, 20);
            bgPalette[BorderShadowColor] = hsvToRgb15(baseHue + 20, 9, 7);

            for (int type = 0; type < ShapeCount; ++type)
            {
                const int hue = normalizeHue(baseHue + type * 360 / ShapeCount);
                const u16 colors[ShadesPerBlock] = {
                    hsvToRgb15(hue, 30, 11),
                    hsvToRgb15(hue, 30, 27),
                    hsvToRgb15(hue, 20, 31),
                };
                for (int shade = 0; shade < ShadesPerBlock; ++shade)
                {
                    const int paletteIndex = BlockColorBase + type * ShadesPerBlock + shade;
                    bgPalette[paletteIndex] = colors[shade];
                    spritePalette[paletteIndex] = colors[shade];
                }
            }
        }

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
                if (x == 0 || y == 0)
                {
                    return BorderHighlightColor;
                }
                if (x == TileSize - 1 || y == TileSize - 1)
                {
                    return BorderShadowColor;
                }
                if (x == 1 || y == 1)
                {
                    return ((x + y) % 4 == 1) ? BorderShadowColor : BorderFillColor;
                }
                if (x == TileSize - 2 || y == TileSize - 2)
                {
                    return ((x + y) % 4 == 2) ? BorderHighlightColor : BorderShadowColor;
                }
                if ((x + y) % 4 == 0)
                {
                    return BorderHighlightColor;
                }
                if ((x + y) % 4 == 2)
                {
                    return BorderShadowColor;
                }
                return BorderFillColor;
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
            selectNextShape();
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
            renderer.draw(_board, _piece, _isGameOver, _progression.getScore(), _progression.getLevel(), _progression.getLinesCleared(), fps, experiencePercent, _progression.getPiecesSpawned(), _nextShape);
        }

    private:
        Board _board;
        int _nextShape = 0;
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

        void selectNextShape()
        {
            _nextShape = std::rand() % ShapeCount;
        }

        void spawnPiece()
        {
            _piece.type = _nextShape;
            selectNextShape();
            int shapeOffsetY = ShapeSize;
            int shapeWidth = 0;
            int shapeHeight = 0;
            for (int y = 0; y < ShapeSize; ++y)
            {
                for (int x = 0; x < ShapeSize; ++x)
                {
                    _piece.cells[y][x] = Shapes[_piece.type][y][x];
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
            int linesCleared = 0;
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

                ++linesCleared;
                for (int row = y; row > 0; --row)
                {
                    _board[row] = _board[row - 1];
                }
                _board[0].fill(EmptyCell);
                ++y;
            }
            if (linesCleared > 0)
            {
                _progression.linesCleared(linesCleared);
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
