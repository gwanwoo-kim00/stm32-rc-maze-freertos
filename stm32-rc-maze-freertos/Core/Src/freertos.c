/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * File Name          : freertos.c
  * Description        : Code for freertos applications
  ******************************************************************************
  * @attention
  *
  * Copyright (c) 2026 STMicroelectronics.
  * All rights reserved.
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  * If no LICENSE file comes with this software, it is provided AS-IS.
  *
  ******************************************************************************
  */
/* USER CODE END Header */

/* Includes ------------------------------------------------------------------*/
#include "FreeRTOS.h"
#include "task.h"
#include "main.h"
/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include "cmsis_os.h"
#include "app/car_tasks.h"
#include "driver/motor.h"
#include "driver/button.h"
#include "driver/ultrasonic.h"
#include "driver/bluetooth.h"
#include "app/car_control.h"

/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */

/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/
/* USER CODE BEGIN Variables */

/* USER CODE END Variables */

/* Private function prototypes -----------------------------------------------*/
/* USER CODE BEGIN FunctionPrototypes */

/* USER CODE END FunctionPrototypes */

/* GetIdleTaskMemory prototype (linked to static allocation support) */
void vApplicationGetIdleTaskMemory( StaticTask_t **ppxIdleTaskTCBBuffer, StackType_t **ppxIdleTaskStackBuffer, uint32_t *pulIdleTaskStackSize );

/* USER CODE BEGIN GET_IDLE_TASK_MEMORY */
static StaticTask_t xIdleTaskTCBBuffer;
static StackType_t xIdleStack[configMINIMAL_STACK_SIZE];

void vApplicationGetIdleTaskMemory( StaticTask_t **ppxIdleTaskTCBBuffer, StackType_t **ppxIdleTaskStackBuffer, uint32_t *pulIdleTaskStackSize )
{
  *ppxIdleTaskTCBBuffer = &xIdleTaskTCBBuffer;
  *ppxIdleTaskStackBuffer = &xIdleStack[0];
  *pulIdleTaskStackSize = configMINIMAL_STACK_SIZE;
  /* place for user code */
}
/* USER CODE END GET_IDLE_TASK_MEMORY */

/* Private application code --------------------------------------------------*/
/* USER CODE BEGIN Application */
static car_input_t car_inputs;
static car_output_t car_output;

void car_button_task(void)
{
    button_init();
    for (;;)
    {
        button_update();
        uint8_t auto_event = button_get_press_event(BUTTON_0);
        uint8_t manual_event = button_get_press_event(BUTTON_1);
        uint8_t stop = button_is_pressed(BUTTON_2);
        (void)button_get_press_event(BUTTON_2);
        taskENTER_CRITICAL();
        if (stop) car_inputs.stop = 1;
        else if (manual_event) car_inputs.mode_request = 2;
        else if (auto_event) car_inputs.mode_request = 1;
        taskEXIT_CRITICAL();
        osDelay(5);
    }
}
void car_ultrasonic_task(void)
{
    ultrasonic_init();
    for (;;)
    {
        for (unsigned i = 0; i < ULTRASONIC_COUNT; i++)
        {
            car_range_t sample = {0};
            sample.valid = ultrasonic_read_cm((ultrasonic_id_t)i, &sample.cm);
            sample.tick = HAL_GetTick();
            taskENTER_CRITICAL();
            car_inputs.range[i] = sample;
            taskEXIT_CRITICAL();
            osDelay(60);
        }
    }
}
void car_bluetooth_task(void)
{
    uint32_t old_errors = 0, old_overflows = 0;
#if BT_SET_NAME
    bluetooth_set_name(BT_NEW_NAME);
#endif
    if (!bluetooth_init())
    {
        taskENTER_CRITICAL();
        car_inputs.stop = 1;
        taskEXIT_CRITICAL();
        for (;;) osDelay(100);
    }
    for (;;)
    {
        bluetooth_service();
        uint32_t errors = bluetooth_get_error_count();
        uint32_t overflows = bluetooth_get_overflow_count();
        uint8_t command = 0, mode = 0;

        if (errors != old_errors || overflows != old_overflows) command = 'S';
        old_errors = errors;
        old_overflows = overflows;
        for (unsigned i = 0; i < 64; i++)
        {
            uint8_t data;
            if (!bluetooth_read_byte(&data)) break;
            if (data >= 'a' && data <= 'z') data -= 'a' - 'A';
            switch (data)
            {
            case 'A': mode = 1; command = 0; break;
            case 'M': mode = 2; command = 0; break;
            case 'S':
            case 'F': case 'B': case 'L': case 'R':
            case 'G': case 'I': case 'H': case 'J': command = data; break;
            default: break;
            }
        }
        taskENTER_CRITICAL();
        if (mode) car_inputs.mode_request = mode;
        if (command) { car_inputs.command = command; car_inputs.command_tick = HAL_GetTick(); }
        taskEXIT_CRITICAL();
        osDelay(5);
    }
}
void car_control_task(void)
{
    car_control_t car;
    car_control_init(&car);
    for (;;)
    {
        car_input_t input;
        taskENTER_CRITICAL();
        input = car_inputs;
        car_inputs.stop = car_inputs.mode_request = car_inputs.command = 0;
        taskEXIT_CRITICAL();
        car_output_t output = car_control_step(&car, &input, HAL_GetTick());
        taskENTER_CRITICAL();
        car_output = output;
        taskEXIT_CRITICAL();
        osDelay(10);
    }
}
void car_motor_task(void)
{
    int16_t last_left = 0, last_right = 0;
    uint32_t left_drive_tick = 0, right_drive_tick = 0;
    motor_init();
    for (;;)
    {
        car_output_t output;
        uint8_t stop;
        taskENTER_CRITICAL();
        output = car_output;
        stop = car_inputs.stop;
        taskEXIT_CRITICAL();
        uint32_t now = HAL_GetTick();
        if (stop || (uint32_t)(now - output.tick) >= 100U)
            output.left = output.right = 0;
        if (((last_left * output.left < 0) && (uint32_t)(now - left_drive_tick) < 50U) ||
            ((last_right * output.right < 0) && (uint32_t)(now - right_drive_tick) < 50U))
            output.left = output.right = 0;
        motor_set(output.left, output.right);
        if (output.left) { last_left = output.left; left_drive_tick = now; }
        if (output.right) { last_right = output.right; right_drive_tick = now; }
        osDelay(5);
    }
}


/* USER CODE END Application */
