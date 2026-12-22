HEA Best Assignments

1. Files
Each of the 120 tab-delimited text files contains one HEA task assignment for one benchmark instance. The filename is <instance>_HEA_<best profit>.txt. For example, t50_b10_I_HEA_153.txt reports a profit of 153 for t50_b10_I.

Each file has two columns separated by a tab. Open it in a text editor or select Tab as the delimiter when importing it into a spreadsheet.

2. Reading the assignment
Each row represents one task, in ascending order of Task ID.
- Task ID identifies the task in the original instance.
- Assigned beam is the beam ID (starting at 1). A value of 0 means the task was not scheduled.

3. Solution selection and verification
Each file uses the highest profit from ten independent HEA runs. Ties are resolved by the shortest time to reach that profit, then by the lowest run number.

To recover the profit, sum the original profits of all tasks with a nonzero Assigned beam. All 120 totals match the HEA f_best values in Tables 3-6. The selected assignments also satisfy candidate beam, bandwidth and power constraints.
