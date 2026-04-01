/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * Copyright (c) 2025 Rockchip Electronics Co., Ltd.
 */

#include "hal_bsp.h"
#include "hal_base.h"
#include "unity.h"
#include "unity_fixture.h"

#include "test_dma.h"

#if defined(HAL_PL330_MODULE_ENABLED)
/*************************** DMA DRIVER ****************************/
/***************************** MACRO Definition ******************************/
/***************************** Structure Definition **************************/
/***************************** Function Declare ******************************/

/********************* Private MACRO Definition ******************************/

/********************* Private Structure Definition **************************/

/********************* Private Variable Definition ***************************/
#ifdef HAL_PL330_MODULE_ENABLED
static struct HAL_PL330_DEV *s_pl330;
__ALIGNED(64) static uint8_t mcrTxBuf[PL330_CHAN_BUF_LEN];
__ALIGNED(64) static uint8_t mcrRxBuf[PL330_CHAN_BUF_LEN];
#endif

/********************* Private Function Definition ***************************/

/********************* Public Function Definition ****************************/

#ifdef HAL_PL330_MODULE_ENABLED
int DMA_GetPosition(void *chan)
{
    struct PL330_CHAN *pchan = (struct PL330_CHAN *)chan;

    HAL_ASSERT(pchan);

    return HAL_PL330_GetPosition(pchan);
}

void *DMA_RequestChannel(DMA_DEV *dmac, uint8_t channel)
{
    return (void *)HAL_PL330_RequestChannel(dmac, channel);
}

HAL_Status DMA_ReleaseChannel(void *chan)
{
    struct PL330_CHAN *pchan = (struct PL330_CHAN *)chan;

    HAL_ASSERT(pchan);

    return HAL_PL330_ReleaseChannel(pchan);
}

HAL_Status DMA_PrepareSingle(void *chan, struct DMA_SLAVE_CONFIG *sConfig,
                             uintptr_t buffer, uint32_t length,
                             eDMA_TRANSFER_DIRECTION dir, void *cb, void *cparam)
{
    struct PL330_CHAN *pchan = (struct PL330_CHAN *)chan;

    HAL_ASSERT(pchan);

    HAL_PL330_Config(pchan, sConfig);
    if (dir == DMA_DEV_TO_MEM) {
        HAL_PL330_SetMcBuf(pchan, mcrRxBuf);
    } else {
        HAL_PL330_SetMcBuf(pchan, mcrTxBuf);
    }

    return HAL_PL330_PrepDmaSingle(pchan, buffer, length, dir, cb, cparam);
}

HAL_Status DMA_PrepareCyclic(void *chan, struct DMA_SLAVE_CONFIG *sConfig,
                             uintptr_t buffer, uint32_t length, uint32_t period,
                             eDMA_TRANSFER_DIRECTION dir, void *cb, void *cparam)
{
    struct PL330_CHAN *pchan = (struct PL330_CHAN *)chan;

    HAL_ASSERT(pchan);

    HAL_PL330_Config(pchan, sConfig);
    if (dir == DMA_DEV_TO_MEM) {
        HAL_PL330_SetMcBuf(pchan, mcrRxBuf);
    } else {
        HAL_PL330_SetMcBuf(pchan, mcrTxBuf);
    }

    return HAL_PL330_PrepDmaCyclic(pchan, buffer, length, period, dir, cb, cparam);
}

HAL_Status DMA_Start(void *chan)
{
    struct PL330_CHAN *pchan = (struct PL330_CHAN *)chan;

    HAL_ASSERT(pchan);

    return HAL_PL330_Start(pchan);
}

HAL_Status DMA_Stop(void *chan)
{
    struct PL330_CHAN *pchan = (struct PL330_CHAN *)chan;

    HAL_ASSERT(pchan);

    return HAL_PL330_Stop(pchan);
}

#define TSIZE        64
#define TEST_CHANNEL 0

#if defined(HAL_NVIC_MODULE_ENABLED)
static void HAL_PL330_Handler(void)
{
    HAL_PL330_IrqHandler(s_pl330);
    if (s_pl330->chans[TEST_CHANNEL].desc.callback) {
        s_pl330->chans[TEST_CHANNEL].desc.callback(s_pl330->chans[TEST_CHANNEL].desc.cparam);
    }
}
#elif defined(HAL_GIC_MODULE_ENABLED)
static void HAL_PL330_Handler(uint32_t irq, void *args)
{
    struct HAL_PL330_DEV *pl330 = (struct HAL_PL330_DEV *)args;

    HAL_PL330_IrqHandler(pl330);
    if (pl330->chans[TEST_CHANNEL].desc.callback) {
        pl330->chans[TEST_CHANNEL].desc.callback(pl330->chans[TEST_CHANNEL].desc.cparam);
    }
}
#endif

static void PL330_Init(DMA_DEV *dmac)
{
    uint32_t ret;
    struct HAL_PL330_DEV *pl330 = dmac;

    ret = HAL_PL330_Init(pl330);
    TEST_ASSERT(ret == HAL_OK);

    s_pl330 = pl330;

#if defined(HAL_NVIC_MODULE_ENABLED)
    HAL_NVIC_SetIRQHandler(pl330->irq[0], (NVIC_IRQHandler) & HAL_PL330_Handler);
    HAL_NVIC_SetIRQHandler(pl330->irq[1], (NVIC_IRQHandler) & HAL_PL330_Handler);
    HAL_NVIC_EnableIRQ(pl330->irq[0]);
    HAL_NVIC_EnableIRQ(pl330->irq[1]);
#elif defined(HAL_GIC_MODULE_ENABLED)
    HAL_IRQ_HANDLER_SetIRQHandler(pl330->irq[0], HAL_PL330_Handler, pl330);
    HAL_IRQ_HANDLER_SetIRQHandler(pl330->irq[1], HAL_PL330_Handler, pl330);
    HAL_GIC_Enable(pl330->irq[0]);
    HAL_GIC_Enable(pl330->irq[1]);
#endif
}

HAL_Status DMA_Init(DMA_DEV *dmac)
{
    PL330_Init(dmac);

    return HAL_OK;
}
#else
int DMA_GetPosition(void *chan)
{
    return HAL_ERROR;
}

void *DMA_RequestChannel(DMA_DEV *dmac, uint8_t channel)
{
    return HAL_ERROR;
}

HAL_Status DMA_ReleaseChannel(void *chan)
{
    return HAL_ERROR;
}

HAL_Status DMA_PrepareSingle(void *chan, struct DMA_SLAVE_CONFIG *sConfig,
                             uintptr_t buffer, uint32_t length,
                             eDMA_TRANSFER_DIRECTION dir, void *cb, void *cparam)
{
    return HAL_ERROR;
}

HAL_Status DMA_PrepareCyclic(void *chan, struct DMA_SLAVE_CONFIG *sConfig,
                             uintptr_t buffer, uint32_t length, uint32_t period,
                             eDMA_TRANSFER_DIRECTION dir, void *cb, void *cparam)
{
    return HAL_ERROR;
}

HAL_Status DMA_Start(void *chan)
{
    return HAL_ERROR;
}

HAL_Status DMA_Stop(void *chan)
{
    return HAL_ERROR;
}

HAL_Status DMA_Init(DMA_DEV *dmac)
{
    return HAL_ERROR;
}

#endif

#endif
