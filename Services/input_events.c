#include "input_events.h"
#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"

static StaticQueue_t event_control;
static uint8_t event_storage[INPUT_QUEUE_DEPTH * sizeof(InputEvent_t)];
static QueueHandle_t events;
static volatile uint32_t scans, lost_events;

void InputEvents_Init(void)
{
    Input_Init();
    events = xQueueCreateStatic(INPUT_QUEUE_DEPTH, sizeof(InputEvent_t), event_storage, &event_control);
    configASSERT(events);
}

bool InputEvents_Take(InputEvent_t *event)
{
    return events && xQueueReceive(events, event, 0) == pdPASS;
}

uint32_t InputEvents_Scans(void) { return scans; }
uint32_t InputEvents_Dropped(void) { return lost_events; }

void scan_task(void *unused)
{
    (void)unused;
    TickType_t last = xTaskGetTickCount();
    for (;;) {
        InputEvent_t e = Input_Scan();
        ++scans;
        if ((e.pressed || e.released || e.delta) && xQueueSend(events, &e, 0) != pdPASS)
            ++lost_events;
        vTaskDelayUntil(&last, pdMS_TO_TICKS(1));
    }
}
