#include <nds.h>
#include <cstdlib>
#include <ctime>
#include <stdio.h>

namespace
{
    constexpr int BoardWidth = 10;
    constexpr int BoardHeight = 20;
    constexpr int ShapeSize = 4;

    const char Shapes[7][ShapeSize][ShapeSize + 1] = {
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
                    board[y][x] = false;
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

        void draw() const
        {
            iprintf("\x1b[H");
            iprintf("KLAXYTRIS S:%d L:%d\n", score, lines);
            if (gameOver)
            {
                iprintf(" Game over - START to play again\n");
            }
            else
            {
                iprintf("Arrows move/down A:rot B:drop\n");
            }

            iprintf(" +----------+\n");
            for (int y = 0; y < BoardHeight; ++y)
            {
                iprintf(" |");
                for (int x = 0; x < BoardWidth; ++x)
                {
                    char cell = board[y][x] ? '#' : '.';
                    if (!gameOver && isPieceCell(piece, x, y))
                    {
                        cell = '@';
                    }
                    iprintf("%c", cell);
                }
                iprintf("|\n");
            }
            iprintf(" +----------+\n");
        }

    private:
        bool board[BoardHeight][BoardWidth];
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

        bool isPieceCell(const Piece &candidate, int x, int y) const
        {
            const int pieceX = x - candidate.x;
            const int pieceY = y - candidate.y;
            return pieceX >= 0 && pieceX < ShapeSize &&
                   pieceY >= 0 && pieceY < ShapeSize &&
                   candidate.cells[pieceY][pieceX] == '#';
        }

        void spawnPiece()
        {
            const int type = std::rand() % 7;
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
                        board[piece.y + y][piece.x + x] = true;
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
                    board[0][x] = false;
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
    consoleDemoInit();
    lcdMainOnBottom();
    keysSetRepeat(18, 5);

    Game game;
    game.draw();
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
            game.draw();
        }
    }

    return 0;
}
