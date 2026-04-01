/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * Copyright (c) 2025 Rockchip Electronics Co., Ltd.
 */

#ifndef _UNITY_HAL_DMA_H
#define _UNITY_HAL_DMA_H

#include "hal_base.h"

/********* RK HAL Unity Test Config **************/
#include "test_conf.h"

/************** Unity Config *********************/

#if defined(HAL_PL330_MODULE_ENABLED)
typedef struct HAL_PL330_DEV DMA_DEV;
#else
typedef struct RKDMA_REG DMA_DEV;
#endif

int DMA_GetPosition(void *chan);
void *DMA_RequestChannel(DMA_DEV *dmac, uint8_t channel);
HAL_Status DMA_ReleaseChannel(void *chan);
HAL_Status DMA_PrepareSingle(void *chan, struct DMA_SLAVE_CONFIG *sConfig, uintptr_t buffer, uint32_t length,
                             eDMA_TRANSFER_DIRECTION dir, void *cb, void *cparam);
HAL_Status DMA_PrepareCyclic(void *chan, struct DMA_SLAVE_CONFIG *sConfig, uintptr_t buffer, uint32_t length, uint32_t period,
                             eDMA_TRANSFER_DIRECTION dir, void *cb, void *cparam);
HAL_Status DMA_Start(void *chan);
HAL_Status DMA_Stop(void *chan);
HAL_Status DMA_Init(DMA_DEV *dmac);

#endif
