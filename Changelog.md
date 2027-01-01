# Changelog

All notable changes to this project will be documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),

## [Unreleased]

### Added
- Database Queries are now handled via reflection, which should streamline adding fields to the database (#85)

## [1.1.0] - 12/28/2026

### Added

- Logging is done in parallel in a separate thread and has a maximum amount of memory it uses
- Testing and Cleanup improvements
     - Adds a queue test
     - Cleans up duplicated code in the Database Logging system
     - Clear up packet streaming (#84)
- Discretionary vs Mandatory lane changes: (#33)
    - Lane ends can be specified in input files
    - Cars can now be Required to leave the lane before they end (Mandatory lane changes)
    - Significant testing improvements
- Desired and initial velocities can now have standard deviations for better heterogeneous traffic (#29, #54)
- Logging can be written out at every N time steps rather than every update. Referred to as "Thinning" (#60) 
- Supports and formalizes the idea of an "Environment" representing the lane start, ends and flows (#55)
- Uses pqxx streams to massively speed up database logging
- Adds python scripts to be able to create movies from time series or database runs. 
    - These movies can also zero in on small x and t windows and be sped up. Run `python pytraffic/movie.py -h `for the full options 
 - Submitting a job no longer requires a job name in the api call (#43)
- Jobs can be 0 - > t or start from a checkpoint (#48)
    - Significant Input file changes
    -  New format for checkpoints input files
- Config files have been added to all forms of logging (#35)


### Fixed: 
- Lane changes can now happen into a lane with no cars, allowing lanes to have no flow (#32)
- When querying car data from the API, the "lane" column of the table is no being populated correctly. (#36)
- Database (and API) can now query running jobs (#57)

### Known Limitations: 
Required to build Postgres, libpqxx and oatpp locally before building!
Gcc 16 is the only compiler that can compile on release
