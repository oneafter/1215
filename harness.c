// Fuzz Harness for Clay UI Layout Library
// This harness reads input data and uses it to create UI layouts with Clay

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

#define CLAY_IMPLEMENTATION
#include "clay.h"

// Error handling
void HandleClayErrors(Clay_ErrorData errorData) {
    // In fuzzing, we just print the error and continue
    // ASAN will catch any memory corruption
    fprintf(stderr, "Clay error: %s\n", errorData.errorText.chars);
}

// Simple text measurement function for fuzzing
Clay_Dimensions MeasureText(Clay_StringSlice text, Clay_TextElementConfig *config, void *userData) {
    // Simple approximation for fuzzing purposes
    return (Clay_Dimensions) {
        .width = (float)(text.length * config->fontSize * 0.6), // Approximate character width
        .height = (float)(config->fontSize * 1.2) // Approximate line height
    };
}

// Fuzzing function
int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    if (size < 1 || size > 10240) return 0; // Skip empty or too large inputs

    // Initialize Clay
    uint64_t totalMemorySize = Clay_MinMemorySize();
    Clay_Arena arena = Clay_CreateArenaWithCapacityAndMemory(totalMemorySize, malloc(totalMemorySize));

    if (arena.capacity < totalMemorySize) {
        free(arena.memory);
        return 0;
    }

    // Initialize Clay with error handling
    Clay_Initialize(arena,
                    (Clay_Dimensions) {1024, 768},
                    (Clay_ErrorHandler) {HandleClayErrors});

    // Set text measurement function
    Clay_SetMeasureTextFunction(MeasureText, NULL);

    // Use input data to create layout elements
    Clay_BeginLayout();

    // Create a root container
    Clay_LayoutConfig rootConfig = {
        .padding = {16, 16, 16, 16},
        .childGap = 8,
    };

    CLAY_AUTO_ID({
        .layout = rootConfig,
        .backgroundColor = {240, 240, 240, 255}
    }) {
        // Use input data to vary the layout
        size_t numElements = (size / 32) + 1;
        if (numElements > 50) numElements = 50; // Limit number of elements

        for (size_t i = 0; i < numElements && i * 32 + 32 < size; i++) {
            const uint8_t* chunk = data + (i * 32);

            // Create layout configuration based on input data
            Clay_LayoutConfig elementConfig = {
                .padding = {
                    (uint16_t)(chunk[0] % 20),
                    (uint16_t)(chunk[1] % 20),
                    (uint16_t)(chunk[2] % 20),
                    (uint16_t)(chunk[3] % 20)
                },
                .childGap = (uint16_t)(chunk[8] % 15),
                .childAlignment = {
                    .x = (uint16_t)(chunk[9] % 4),
                    .y = (uint16_t)(chunk[10] % 4)
                },
                .layoutDirection = (uint16_t)(chunk[11] % 2),
                .sizing = {
                    .width = (Clay_SizingAxis){
                        .size = { (float)(chunk[13] % 200 + 50), (float)(chunk[14] % 200 + 50) }
                    },
                    .height = (Clay_SizingAxis){
                        .size = { (float)(chunk[16] % 100 + 20), (float)(chunk[17] % 100 + 20) }
                    }
                }
            };

            // Create text content from input data
            char textContent[17];
            size_t textLen = (chunk[18] % 16) + 1;
            for (size_t j = 0; j < textLen && j < 16; j++) {
                // Create printable characters from input data
                textContent[j] = 32 + (chunk[19 + j] % 95); // Printable ASCII range
            }
            textContent[textLen] = '\0';

            // Create Clay string
            Clay_String textStr = { textContent, textLen };

            // Create text element config
            Clay_TextElementConfig textConfig = {
                .fontId = chunk[24] % 3,
                .fontSize = (uint16_t)(12 + (chunk[25] % 20)),
                .textColor = { chunk[26], chunk[27], chunk[28], 255 },
                .wrapMode = (uint16_t)(chunk[29] % 3)
            };

            // Create layout element
            CLAY_AUTO_ID({
                .layout = elementConfig,
                .backgroundColor = {
                    chunk[20],
                    chunk[21],
                    chunk[22],
                    (uint8_t)(200 + (chunk[23] % 56))
                }
            }) {
                Clay__OpenTextElement(textStr, &textConfig);
                Clay__CloseElement();
            }
        }
    }

    // End layout and generate render commands
    Clay_RenderCommandArray renderCommands = Clay_EndLayout();

    // Process render commands (this exercises more of Clay's code)
    for (uint32_t i = 0; i < renderCommands.length; i++) {
        Clay_RenderCommand command = renderCommands.internalArray[i];
        // Access command fields to ensure they're properly processed
        volatile Clay_BoundingBox boundingBox = command.boundingBox;
        (void)boundingBox; // Suppress unused variable warning
    }

    // Cleanup
    free(arena.memory);

    return 0; // Non-zero return values are reserved for future use
}

// Main function for standalone execution (not used by AFL)
int main(int argc, char **argv) {
    if (argc < 2) {
        fprintf(stderr, "Usage: %s <input_file>\n", argv[0]);
        return 1;
    }

    FILE *file = fopen(argv[1], "rb");
    if (!file) {
        perror("Failed to open file");
        return 1;
    }

    // Get file size
    fseek(file, 0, SEEK_END);
    long file_size = ftell(file);
    fseek(file, 0, SEEK_SET);

    if (file_size <= 0 || file_size > 10240) {
        fprintf(stderr, "Invalid file size\n");
        fclose(file);
        return 1;
    }

    // Read file content
    uint8_t *buffer = malloc(file_size);
    if (!buffer) {
        perror("Failed to allocate memory");
        fclose(file);
        return 1;
    }

    if (fread(buffer, 1, file_size, file) != (size_t)file_size) {
        perror("Failed to read file");
        free(buffer);
        fclose(file);
        return 1;
    }

    fclose(file);

    // Run fuzzer function
    int result = LLVMFuzzerTestOneInput(buffer, file_size);

    free(buffer);
    return result;
}
