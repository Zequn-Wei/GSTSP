1. Compilation and Execution
HEA.cpp is a standalone C++17 source file. Set input_file in main() before compiling.

g++ -O3 -std=c++17 -pthread HEA.cpp -o HEA

Run .\HEA.exe on Windows or ./HEA on Linux or macOS.

2. Input and Output
Input is a .txt file with one task per data row. See README_instances.txt for details.
The default output file, <instance>_HEA_result.txt, records profits, runtimes and task-to-beam assignments for 10 independent runs, followed by summary statistics.

3. Parameter Settings
Leave bandwidth_mhz and power_w at 0 to select the limits automatically from the instance filename.

Set          bandwidth_mhz    power_w
Set_I              10            100
Set_II             10             10
Set_III             5              5
Set_IV              5            100
Set_V              10            100
Set_VI             10            100

Each run stops after 100 generations or at the time limit, whichever comes first. The limit is 2,400 s for fewer than 5,000 tasks and 4,800 s otherwise.
