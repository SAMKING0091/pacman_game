#include "crow.h"
#include <chrono>
#include <thread>
#include <mutex>
#include <string>
#include <set>
#include <utility>

// 0 = Empty, 1 = Wall, 2 = Dot, 3 = Pacman, 4 = Ghost
int grid[10][10] = {
    {1, 1, 1, 1, 1, 1, 1, 1, 1, 1},
    {1, 3, 2, 2, 1, 2, 2, 2, 2, 1},
    {1, 1, 1, 2, 1, 2, 1, 1, 2, 1},
    {1, 2, 2, 2, 2, 2, 2, 1, 2, 1},
    {1, 2, 1, 1, 1, 1, 2, 1, 2, 1},
    {1, 2, 2, 2, 4, 1, 2, 2, 2, 1},
    {1, 1, 1, 1, 2, 1, 1, 1, 2, 1},
    {1, 2, 2, 2, 2, 2, 2, 2, 2, 1},
    {1, 2, 1, 1, 1, 1, 1, 1, 2, 1},
    {1, 1, 1, 1, 1, 1, 1, 1, 1, 1}};

int pacX = 1, pacY = 1;
int ghostX = 5, ghostY = 4;
std::string currentDir = "STOP";
std::mutex gameMutex;

// Game Systems Tracking
int playerScore = 0;
std::set<std::pair<int, int>> visitedPositions;

// Generates the map JSON and appends the real-time score metric
std::string getGameStateJson()
{
    std::string json = "{\"score\":" + std::to_string(playerScore) + ",\"map\":[";
    for (int i = 0; i < 10; i++)
    {
        json += "[";
        for (int j = 0; j < 10; j++)
        {
            json += std::to_string(grid[i][j]) + (j < 9 ? "," : "");
        }
        json += "]";
        if (i < 9)
            json += ",";
    }
    json += "]}";
    return json;
}

void gameLoop(crow::websocket::connection &conn)
{
    // Initialize start position as visited so he doesn't instantly lose points standing still
    visitedPositions.insert({pacX, pacY});
    int tileUnderGhost = 2; // Ghost starts on a dot

    while (true)
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(300));
        std::lock_guard<std::mutex> lock(gameMutex);

        int nextX = pacX, nextY = pacY;
        if (currentDir == "UP")
            nextX--;
        else if (currentDir == "DOWN")
            nextX++;
        else if (currentDir == "LEFT")
            nextY--;
        else if (currentDir == "RIGHT")
            nextY++;

        // If the movement path isn't a wall block
        if (grid[nextX][nextY] != 1)
        {
            // Clear the old Pacman position to 0 (Empty)
            grid[pacX][pacY] = 0;

            pacX = nextX;
            pacY = nextY;

            std::pair<int, int> currentPos = {pacX, pacY};

            if (visitedPositions.find(currentPos) != visitedPositions.end())
            {
                // Backtracking penalty: Only penalize if player is actively moving through old territory
                if (currentDir != "STOP")
                {
                    playerScore -= 5;
                }
            }
            else
            {
                // Discovery reward: First time entering this tile matrix
                playerScore += 10;
                visitedPositions.insert(currentPos);
            }

            // Put Pacman in his new position on the backend map
            grid[pacX][pacY] = 3;
        }

        // Restores whatever was under the ghost before it moved
        grid[ghostX][ghostY] = tileUnderGhost;

        // Basic linear path tracking AI for Ghost
        if (ghostX < pacX && grid[ghostX + 1][ghostY] != 1)
            ghostX++;
        else if (ghostX > pacX && grid[ghostX - 1][ghostY] != 1)
            ghostX--;
        else if (ghostY < pacY && grid[ghostX][ghostY + 1] != 1)
            ghostY++;
        else if (ghostY > pacY && grid[ghostX][ghostY - 1] != 1)
            ghostY--;

        // Save the background tile value under the ghost's new target square
        tileUnderGhost = grid[ghostX][ghostY];
        if (tileUnderGhost == 3)
        {
            tileUnderGhost = 0; // If it hits Pacman, treat it as empty space underneath
        }

        // Render ghost position on the layout grid
        grid[ghostX][ghostY] = 4;

        conn.send_text(getGameStateJson());
    }
}

int main()
{
    crow::SimpleApp app;

    CROW_ROUTE(app, "/game")
        .websocket(&app)
        .onopen([&](crow::websocket::connection &conn)
                { std::thread([&conn]()
                              { gameLoop(conn); })
                      .detach(); })
        .onmessage([&](crow::websocket::connection &, const std::string &data, bool is_binary)
                   {
        if (!is_binary) {
            std::lock_guard<std::mutex> lock(gameMutex);
            currentDir = data; 
        } });

    app.port(18080).multithreaded().run();
}