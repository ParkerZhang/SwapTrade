# SwapTrade

This project consolidates three separate trading system projects:
1. OrderMatch - Handles swap order matching (formerly SwapOrderMatch)
2. ExecutorManagement - Manages trade execution
3. OrderManagement - Handles order processing and management

## Structure

```
SwapTrade/
├── CMakeLists.txt          # Main build file
├── README.md               # This file
├── common/                 # Shared components (to be developed)
├── ordermatch/             # Order Match functionality (formerly SwapOrderMatch)
│   └── src/                # Source files
├── executormanagement/     # Executor Management functionality
│   └── src/                # Source files
└── ordermanagement/        # Order Management functionality
    └── src/                # Source files
```

## Building

Each component can be built individually:

```bash
mkdir build
cd build
cmake ..
make
```

This will generate three executables:
- `OrderMatch`
- `ExecutorManagement`
- `OrderManagement`

## Components

### OrderMatch
Handles swap order matching functionality (formerly SwapOrderMatch).

### ExecutorManagement
Manages trade execution processes.

### OrderManagement
Handles order processing, validation, and management.

## Dependencies

- QuickFIX/n (for FIX protocol handling)
- cpp-httplib (for HTTP communication)
- CMake 3.10+
- C++17 compiler
