1. Instance Naming Convention
Instance files are named using the following format:

tX_bY_Z.txt

Where:
- X: Number of tasks
- Y: Number of beams
- Z: Set ID (I~VI)

Example: t50_b10_I.txt represents an instance with 50 tasks and 10 beams belonging to Set_I.

2. Data Structure
The data is structured as follows:

structure of data
////////////////////////////////////////////////////////
Task ID    [start,end]    bandwidth demand    candidate beams    profit    power demand

Notes:
- Each row represents a single task.
- Lines starting with # are comments.

Examples:
1, [22,24], 1, [1,2,4,5,6,7,8,10], 3, 2

3. Description of the Six Instance Sets
- Set_I (Base Diversity Scenario): Candidate beam range [1,m]; 24 checkpoints; Cb=10, Pb=100.
- Set_II (Conventional Diversity Scenario): Candidate beam range [1,0.5m]; 48 checkpoints; Cb=10, Pb=10.
- Set_III (High-Difficulty Conventional Scenario): Candidate beam range [1,0.25m]; 96 checkpoints; Cb=5, Pb=5.
- Set_IV (Extreme Low-Capacity Scenario): Cb=5; Pb=100.
- Set_V (Extreme Temporal Overlap Scenario): Start times are concentrated within the interval [1,12]; maximum duration is 24; Cb=10; Pb=100.
- Set_VI (Extreme Large-Scale Imbalance Scenario): Task count ranges from 100,000 to 200,000; beam count ranges from 50 to 1,000; Cb=10; Pb=100.

4. Usage Instructions
Before execution, please configure capacity and power_capacity according to the settings of the corresponding set.

