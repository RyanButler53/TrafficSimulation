## Input Files
Files in this folder are sample input files to the traffic simulator. 

They can all be run as 
`./traffic <input>.yml`

The files in the `tests` folder are yaml files used for the unit and integration tests.  The files in the `cases` folder are yaml files 
used in the CI pipeline with no logging.  They are good test cases to confirm simulation functionality is working as expected. 
The files in this folder are specific cases with logging turned on to illustrate writing to a sink and restarting the simulation at
a checkpoint. 

### Cases in this folder: 
- `2lane.yml`: Simulates two lanes with one starting from a standstill and the other starting from 35 m/s. This case creates checkpoints at t = [100,200,300]
- `2lane-checkpoint.yml`: Runs the same simulation as 2lane.yml except starting from the t = 200 checkpoint and going until t = 2000
- `3lane.yml`: Simulates 3 lanes of traffic for 8000 seconds. All 3 lanes start near the desired velocity
- `zeroFlow.yml`: Simulates 2 lanes of traffic but the right lane has no incoming flow. 
- `simpleLaneClosure.yml`: Simulates two lanes of traffic with equal flows but the right lane is closed from x = 1000, to x = 2000. 
- `lane_closure.yml` Simulates having lanes closed and opening another lane. The right lane is closed from x = 2000 to x = 5000 and a left lane opens at x = 6000. 