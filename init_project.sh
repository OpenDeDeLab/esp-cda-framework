#!/bin/bash
# ESP-IDF CDA Template - Project Initialization Script

set -e

echo "=== ESP-IDF CDA Template Initialization ==="
echo ""

# Get project name
read -p "Enter project name (e.g., my_iot_device): " PROJECT_NAME

if [ -z "$PROJECT_NAME" ]; then
    echo "Error: Project name cannot be empty"
    exit 1
fi

# Validate project name (alphanumeric and underscore only)
if [[ ! "$PROJECT_NAME" =~ ^[a-zA-Z][a-zA-Z0-9_]*$ ]]; then
    echo "Error: Project name must start with letter and contain only letters, numbers, underscores"
    exit 1
fi

echo ""
echo "Initializing project: $PROJECT_NAME"
echo ""

# Update CMakeLists.txt project name
sed -i.bak "s/project(taipei)/project($PROJECT_NAME)/" CMakeLists.txt && rm CMakeLists.txt.bak

echo "✓ Updated CMakeLists.txt"

# Remove git history for fresh start
if [ -d ".git" ]; then
    read -p "Remove existing git history? (y/n): " REMOVE_GIT
    if [ "$REMOVE_GIT" = "y" ]; then
        rm -rf .git
        git init
        echo "✓ Initialized fresh git repository"
    fi
fi

# Remove this script after initialization
read -p "Remove init script? (y/n): " REMOVE_SCRIPT
if [ "$REMOVE_SCRIPT" = "y" ]; then
    rm -- "$0"
    echo "✓ Removed init script"
fi

echo ""
echo "=== Initialization Complete ==="
echo ""
echo "Next steps:"
echo "  1. Set target chip:  idf.py set-target esp32c2"
echo "  2. Configure:        idf.py menuconfig"
echo "  3. Build:            idf.py build"
echo "  4. Flash:            idf.py -p /dev/ttyUSB0 flash monitor"
echo ""
echo "See docs/development-guide.md for architecture details."
