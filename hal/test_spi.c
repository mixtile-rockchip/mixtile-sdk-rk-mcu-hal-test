/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * Copyright (c) 2022 Rockchip Electronics Co., Ltd.
 */

#include "hal_bsp.h"
#include "hal_base.h"
#include "unity.h"
#include "unity_fixture.h"

#include "test_dma.h"
#include "test_spi.h"

#if defined(HAL_SPI_MODULE_ENABLED) && defined(UNITY_HAL_SPI)
/*************************** SPI DRIVER ****************************/
/***************************** MACRO Definition ******************************/
/***************************** Structure Definition **************************/

struct SPI_DEVICE_CLASS {
    /* Hal */
    struct SPI_HANDLE instance;
    const struct HAL_SPI_DEV *halDev;

    /* status */
    bool irq;
    uint32_t done;
    uint32_t state;

    /* dma */
    DMA_DEV *dmac;
    uint32_t dmaBurstSize;
    void *dmaRxChan;
    void *dmaTxChan;

    uint32_t dmaCyclicPeriod;
    const void *dmaCyclicSendBuf;
    void *dmaCyclicRecvBuf;
    uint32_t dmaCyclicLength;
    uint8_t dmaCyclicChipSelect;
};

/***************************** Function Declare ******************************/

/********************* Private MACRO Definition ******************************/

#define SPI_MAX_SCLK_RATE 200000000

#define DEFINE_ROCKCHIP_SPI_HAL(ID)      \
                                         \
                                         \
struct SPI_DEVICE_CLASS gSpiHalDev##ID = \
{                                        \
    .halDev = &g_spi##ID##Dev,           \
};                                       \

#define ROCKCHIP_SPI_HAL(ID) gSpiHalDev##ID

#define RXBUSY (1 << 0)
#define TXBUSY (1 << 1)

#define ROCKCHIP_SPI_TX_IDLE_TIMEOUT 20

/********************* Private Structure Definition **************************/

/********************* Private Variable Definition ***************************/
/* Define SPI resource */
#ifdef SPI0
DEFINE_ROCKCHIP_SPI_HAL(0)
#endif
#ifdef SPI1
DEFINE_ROCKCHIP_SPI_HAL(1)
#endif
#ifdef SPI2
DEFINE_ROCKCHIP_SPI_HAL(2)
#endif
#ifdef SPI3
DEFINE_ROCKCHIP_SPI_HAL(3)
#endif

/* Add SPI resource to group */
struct SPI_DEVICE_CLASS *gSpiHalDev[SPI_DEVICE_MAX] =
{
#ifdef SPI0
    &ROCKCHIP_SPI_HAL(0),
#else
    NULL,
#endif
#ifdef SPI1
    &ROCKCHIP_SPI_HAL(1),
#else
    NULL,
#endif
#ifdef SPI2
    &ROCKCHIP_SPI_HAL(2),
#else
    NULL,
#endif
#ifdef SPI3
    &ROCKCHIP_SPI_HAL(3),
#else
    NULL,
#endif
};

static struct SPI_DEVICE_CLASS *s_spi;
static uint32_t testDMACyclicTxLoops;
static uint32_t testDMACyclicRxLoops;

/********************* Private Function Definition ***************************/

/********************* Public Function Definition ****************************/

HAL_Status SPI_Configure(uint8_t id, struct RK_SPI_CONFIG *configuration)
{
    struct SPI_DEVICE_CLASS *spi = (struct SPI_DEVICE_CLASS *)gSpiHalDev[id];
    struct SPI_HANDLE *pSPI = &spi->instance;
    struct SPI_CONFIG *pSPIConfig = &pSPI->config;

    /* Data width */
    if (configuration->dataWidth <= 8) {
        pSPIConfig->nBytes = CR0_DATA_FRAME_SIZE_8BIT;
    } else if (configuration->dataWidth <= 16) {
        pSPIConfig->nBytes = CR0_DATA_FRAME_SIZE_16BIT;
    } else {
        return HAL_ERROR;
    }

    /* CPOL */
    if (configuration->mode & RK_SPI_CPOL) {
        pSPIConfig->clkPolarity = CR0_POLARITY_HIGH;
    } else {
        pSPIConfig->clkPolarity = CR0_POLARITY_LOW;
    }

    /* CPHA */
    if (configuration->mode & RK_SPI_CPHA) {
        pSPIConfig->clkPhase = CR0_PHASE_2EDGE;
    } else {
        pSPIConfig->clkPhase = CR0_PHASE_1EDGE;
    }

    /* MSB or LSB */
    if (configuration->mode & RK_SPI_MSB) {
        pSPIConfig->firstBit = CR0_FIRSTBIT_MSB;
    } else {
        pSPIConfig->firstBit = CR0_FIRSTBIT_LSB;
    }

    /* Master or Slave */
    if (configuration->mode & RK_SPI_SLAVE) {
        pSPIConfig->opMode = CR0_OPM_SLAVE;
    } else {
        pSPIConfig->opMode = CR0_OPM_MASTER;
    }

    /* CSM cycles */
    pSPIConfig->csm = CR0_CSM((configuration->mode & RK_SPI_CSM_MASK) >> RK_SPI_CSM_SHIFT);

#ifdef HAL_CRU_MODULE_ENABLED
    pSPI->maxFreq = HAL_CRU_ClkGetFreq(spi->halDev->clkId);
    pSPIConfig->speed = configuration->maxHz;

    if (pSPIConfig->opMode == CR0_OPM_MASTER) {
        if (pSPI->config.speed > HAL_SPI_MASTER_MAX_SCLK_OUT) {
            pSPI->config.speed = HAL_SPI_MASTER_MAX_SCLK_OUT;
        }

        /* the master minimum divisor is 2 */
        if (pSPI->maxFreq < 2 * pSPI->config.speed) {
            HAL_CRU_ClkSetFreq(spi->halDev->clkId, 2 * pSPI->config.speed);
            pSPI->maxFreq = HAL_CRU_ClkGetFreq(spi->halDev->clkId);
            HAL_DBG("SPI SCLK is in maxFreq %ldHz in master mode\n", pSPI->maxFreq);
        }
    } else {
        if (pSPI->config.speed > HAL_SPI_SLAVE_MAX_SCLK_OUT) {
            pSPI->config.speed = HAL_SPI_SLAVE_MAX_SCLK_OUT;
        }

        /* the slave minimum divisor is 6 */
        if (pSPI->maxFreq < 6 * pSPI->config.speed) {
            HAL_CRU_ClkSetFreq(spi->halDev->clkId, 6 * pSPI->config.speed);
            pSPI->maxFreq = HAL_CRU_ClkGetFreq(spi->halDev->clkId);
            HAL_DBG("SPI SCLK is in maxFreq %ldHz in slave mode\n", pSPI->maxFreq);
        }
    }
#else
    pSPI->maxFreq = SPI_MAX_SCLK_RATE;
    pSPIConfig->speed = configuration->maxHz;
#endif
    /* Set unkown */
    pSPI->config.xfmMode = 0xffffffff;
    pSPI->config.configured = true;

    return HAL_OK;
}

int SPI_WaitIdle(struct SPI_DEVICE_CLASS *spi)
{
    struct SPI_HANDLE *pSPI = &spi->instance;
    uint32_t start;

    start = HAL_GetTick();
    while (HAL_SPI_QueryBusState(pSPI) != HAL_OK) {
        if ((HAL_GetTick() - start) > ROCKCHIP_SPI_TX_IDLE_TIMEOUT) {
            return HAL_TIMEOUT;
        }
    }

    return HAL_OK;
}

static uint32_t SPI_CalcBurstSize(uint32_t data_len)
{
    uint32_t i;

    /* burst size: 1, 2, 4, 8 */
    for (i = 1; i < 8; i <<= 1) {
        if (data_len & i) {
            break;
        }
    }

    /* DW_DMA is not support burst 2 */
    if (i == 2) {
        i = 1;
    }

    return i;
}

static void SPI_DmaRxCb(void *data)
{
    struct SPI_DEVICE_CLASS *spi = data;
    struct SPI_HANDLE *pSPI = &spi->instance;
    void *cur_buf;
    int ret, pos;

    if (spi->dmaCyclicPeriod) {
        ret = HAL_SPI_DMACyclicCallBackHandler(pSPI);
        if (ret) {
            HAL_DBG_ERR("%s spi error, ret=%x\n", __func__, ret);
            spi->state &= ~RXBUSY;

            return;
        }

        /* to-do */
        pos = DMA_GetPosition(spi->dmaRxChan);
        if (pos == 0) {
            cur_buf = spi->dmaCyclicRecvBuf + spi->dmaCyclicLength - spi->dmaCyclicPeriod;
        } else {
            cur_buf = spi->dmaCyclicRecvBuf + pos - spi->dmaCyclicPeriod;
        }
#ifdef HAL_DCACHE_MODULE_ENABLED
        HAL_DCACHE_InvalidateByRange((uintptr_t)cur_buf, spi->dmaCyclicPeriod);
#endif
        testDMACyclicRxLoops++;
        HAL_DBG("%s to-od %p-%p cur_pos=%p length=0x%lx\n", __func__,
                spi->dmaCyclicRecvBuf,
                spi->dmaCyclicRecvBuf + spi->dmaCyclicLength,
                cur_buf,
                spi->dmaCyclicPeriod);
        //HAL_DBG_HEX("rx:", cur_buf, 1, spi->dmaCyclicPeriod);
    } else {
        spi->state &= ~RXBUSY;
    }
    if (!(spi->state & TXBUSY)) {
        spi->done = 1;
    }
}

static void SPI_DmaTxCb(void *data)
{
    struct SPI_DEVICE_CLASS *spi = data;
    struct SPI_HANDLE *pSPI = &spi->instance;
    const void *next_buf;
    int ret, pos;

    if (spi->dmaCyclicPeriod) {
        ret = HAL_SPI_DMACyclicCallBackHandler(pSPI);
        if (ret) {
            HAL_DBG("%s spi error, ret=%x\n", __func__, ret);
            spi->state &= ~TXBUSY;

            return;
        }

        /* to-do */
        pos = DMA_GetPosition(spi->dmaTxChan);
        if (pos == spi->dmaCyclicLength) {
            next_buf = spi->dmaCyclicSendBuf;
        } else {
            next_buf = spi->dmaCyclicSendBuf + pos;
        }
#ifdef HAL_DCACHE_MODULE_ENABLED
        HAL_DCACHE_CleanByRange((uintptr_t)next_buf, spi->dmaCyclicPeriod);
#endif
        testDMACyclicTxLoops++;
        HAL_DBG("%s to-od %p-%p next_pos=%p length=0x%lx\n", __func__,
                spi->dmaCyclicSendBuf,
                spi->dmaCyclicSendBuf + spi->dmaCyclicLength,
                next_buf,
                spi->dmaCyclicPeriod);
    } else {
        spi->state &= ~TXBUSY;
    }
    if (!(spi->state & RXBUSY)) {
        spi->done = 1;
    }
}

static int SPI_DmaPrepare(struct SPI_DEVICE_CLASS *spi, struct RK_SPI_MESSAGE *message)
{
    struct SPI_HANDLE *pSPI = &spi->instance;
    int ret = 0;
    struct DMA_SLAVE_CONFIG sConfig;

    spi->state &= ~RXBUSY;
    spi->state &= ~TXBUSY;

    if (spi->dmaCyclicPeriod) {
        spi->dmaCyclicLength = 0;
        spi->dmaCyclicSendBuf = NULL;
        spi->dmaCyclicRecvBuf = NULL;
        if (spi->dmaCyclicPeriod < spi->dmaBurstSize) {
            HAL_DBG_ERR("%s failed, period=%ld < burst=%ld\n", __func__, spi->dmaCyclicPeriod, spi->dmaBurstSize);

            return HAL_INVAL;
        }
    }

    /* Configure rx firstly. */
    if (message->recvBuf) {
        memset(&sConfig, 0, sizeof(struct DMA_SLAVE_CONFIG));
        spi->dmaRxChan = DMA_RequestChannel(spi->dmac, spi->halDev->rxDma.channel);
        sConfig.direction = spi->halDev->rxDma.direction;
        sConfig.srcAddr = spi->halDev->rxDma.addr;
        sConfig.dstAddr = (uintptr_t)message->recvBuf;
        sConfig.srcAddrWidth = pSPI->config.nBytes;
        sConfig.dstAddrWidth = pSPI->config.nBytes;
        sConfig.srcMaxBurst = spi->dmaBurstSize;
        sConfig.dstMaxBurst = spi->dmaBurstSize;
        if (spi->dmaCyclicPeriod) {
            spi->dmaCyclicLength = message->length;
            spi->dmaCyclicRecvBuf = message->recvBuf;
            ret = DMA_PrepareCyclic(spi->dmaRxChan, &sConfig, (uintptr_t)message->recvBuf,
                                    message->length, spi->dmaCyclicPeriod,
                                    spi->halDev->rxDma.direction, SPI_DmaRxCb, spi);
        } else {
            ret = DMA_PrepareSingle(spi->dmaRxChan, &sConfig,
                                    (uintptr_t)message->recvBuf, message->length,
                                    spi->halDev->rxDma.direction, SPI_DmaRxCb, spi);
        }
        if (ret) {
            DMA_ReleaseChannel(spi->dmaRxChan);

            return ret;
        }
#ifdef HAL_DCACHE_MODULE_ENABLED
        HAL_DCACHE_CleanByRange((uintptr_t)message->recvBuf, message->length);
#endif
    }

    if (message->sendBuf) {
        memset(&sConfig, 0, sizeof(struct DMA_SLAVE_CONFIG));
        spi->dmaTxChan = DMA_RequestChannel(spi->dmac, spi->halDev->txDma.channel);
        sConfig.direction = spi->halDev->txDma.direction;
        sConfig.srcAddr = (uintptr_t)message->sendBuf;
        sConfig.dstAddr = spi->halDev->txDma.addr;
        sConfig.srcAddrWidth = pSPI->config.nBytes;
        sConfig.dstAddrWidth = pSPI->config.nBytes;
        sConfig.srcMaxBurst = spi->dmaBurstSize;
        sConfig.dstMaxBurst = spi->dmaBurstSize;
        if (spi->dmaCyclicPeriod) {
            spi->dmaCyclicLength = message->length;
            spi->dmaCyclicSendBuf = message->sendBuf;
            ret = DMA_PrepareCyclic(spi->dmaTxChan, &sConfig,
                                    (uintptr_t)message->sendBuf, message->length, spi->dmaCyclicPeriod,
                                    spi->halDev->txDma.direction, SPI_DmaTxCb, spi);
        } else {
            ret = DMA_PrepareSingle(spi->dmaTxChan, &sConfig,
                                    (uintptr_t)message->sendBuf, message->length, spi->halDev->txDma.direction,
                                    SPI_DmaTxCb, spi);
        }
        if (ret) {
            DMA_ReleaseChannel(spi->dmaTxChan);

            return ret;
        }
#ifdef HAL_DCACHE_MODULE_ENABLED
        HAL_DCACHE_CleanByRange((uintptr_t)message->sendBuf, message->length);
#endif
    }

    if (message->recvBuf) {
        spi->state |= RXBUSY;
        ret = DMA_Start(spi->dmaRxChan);
    }

    if (message->sendBuf) {
        spi->state |= TXBUSY;
        ret = DMA_Start(spi->dmaTxChan);
    }

    return ret;
}

static int32_t SPI_DmaCyclicInit(uint8_t id, uint32_t length, uint32_t period)
{
    struct SPI_DEVICE_CLASS *spi = (struct SPI_DEVICE_CLASS *)gSpiHalDev[id];
    uint32_t burst;

    burst = SPI_CalcBurstSize(length);
    if (period < burst) {
        HAL_DBG_ERR("%s failed, period=%ld < burst=%ld\n", __func__, period, burst);

        return HAL_INVAL;
    }

    spi->dmaCyclicPeriod = period;

    return 0;
}

static int32_t SPI_DmaCyclicStart(uint8_t id, struct RK_SPI_MESSAGE *message)
{
    struct SPI_DEVICE_CLASS *spi = (struct SPI_DEVICE_CLASS *)gSpiHalDev[id];
    struct SPI_HANDLE *pSPI = &spi->instance;

    if (id >= SPI_DEVICE_MAX || !spi->dmac) {
        HAL_DBG_ERR("%s input invalid, dma=%p\n", __func__, spi->dmac);

        return HAL_INVAL;
    }

    spi->dmaCyclicChipSelect = message->ch;

#if defined(HAL_RKDMA_MODULE_ENABLED)
    spi->dmaBurstSize = 1;
#else
    spi->dmaBurstSize = SPI_CalcBurstSize(message->length);
#endif
    pSPI->dmaBurstSize = spi->dmaBurstSize;

    HAL_SPI_Configure(pSPI, message->sendBuf, message->recvBuf, message->length);

    if (message->csTake) {
        HAL_SPI_SetCS(pSPI, message->ch, true);
    }

    if (spi->dmac && !HAL_SPI_CanDma(pSPI)) {
        HAL_DBG_ERR("%s failed to enable DMA cyclic mode\n", __func__);

        return HAL_INVAL;
    }

    HAL_SPI_DmaTransfer(pSPI);
    SPI_DmaPrepare(spi, message);

    return message->length;
}

static int32_t SPI_DmaCyclicDeinit(uint8_t id)
{
    struct SPI_DEVICE_CLASS *spi = (struct SPI_DEVICE_CLASS *)gSpiHalDev[id];
    struct SPI_HANDLE *pSPI = &spi->instance;

    if (id >= SPI_DEVICE_MAX) {
        HAL_DBG_ERR("%s input invalid\n", __func__);

        return HAL_INVAL;
    }

    if (spi->dmaCyclicSendBuf) {
        DMA_Stop(spi->dmaTxChan);
        DMA_ReleaseChannel(spi->dmaTxChan);
    }

    if (spi->dmaCyclicRecvBuf) {
        DMA_Stop(spi->dmaRxChan);
        DMA_ReleaseChannel(spi->dmaRxChan);
    }

    /* Disable SPI when finished. */
    HAL_SPI_Stop(pSPI);

    HAL_SPI_SetCS(pSPI, spi->dmaCyclicChipSelect, false);

    spi->dmaCyclicLength = 0;
    spi->dmaCyclicSendBuf = NULL;
    spi->dmaCyclicRecvBuf = NULL;
    spi->dmaCyclicPeriod = 0;

    return HAL_OK;
}

static int32_t SPI_ReadAndWrite(uint8_t id, struct RK_SPI_MESSAGE *message)
{
    struct SPI_DEVICE_CLASS *spi = (struct SPI_DEVICE_CLASS *)gSpiHalDev[id];
    struct SPI_HANDLE *pSPI = &spi->instance;
    uint64_t timeout;
    int32_t ret = HAL_OK;
    uint32_t start, timeoutMs;

    if (id >= SPI_DEVICE_MAX) {
        HAL_DBG_ERR("%s input invalid\n", __func__);

        return HAL_INVAL;
    }

    HAL_SPI_Configure(pSPI, message->sendBuf, message->recvBuf, message->length);

    if (message->csTake) {
        HAL_SPI_SetCS(pSPI, message->ch, true);
    }

    /* Use poll mode for master while less fifo length. */
    if (spi->dmac && HAL_SPI_CanDma(pSPI)) {
        spi->dmaBurstSize = 1;
        pSPI->dmaBurstSize = spi->dmaBurstSize;
        HAL_SPI_DmaTransfer(pSPI);
        SPI_DmaPrepare(spi, message);
        if (pSPI->config.opMode == CR0_OPM_MASTER) {
            timeoutMs = HAL_SPI_CalculateTimeout(&spi->instance);
        } else {
            timeoutMs = 0xFFFFFFFF;
        }

        start = HAL_GetTick();
        do {
            if ((HAL_GetTick() - start) > timeoutMs) {
                HAL_DBG_ERR("%s dma tx timeout\n", __func__);

                ret = HAL_TIMEOUT;
                break;
            }
        } while (!spi->done);
        spi->done = 0;

        if (message->sendBuf) {
            DMA_Stop(spi->dmaTxChan);
            DMA_ReleaseChannel(spi->dmaTxChan);
            ret = SPI_WaitIdle(spi);
            if (ret) {
                HAL_DBG_ERR("%s SPI_WaitIdle error, ret=%d\n", __func__, ret);
            }
        }

        if (message->recvBuf) {
#ifdef HAL_DCACHE_MODULE_ENABLED
            HAL_DCACHE_InvalidateByRange((uintptr_t)message->recvBuf, message->length);
#endif
            DMA_Stop(spi->dmaRxChan);
            DMA_ReleaseChannel(spi->dmaRxChan);
        }
    } else {
        if (spi->irq && pSPI->config.opMode == CR0_OPM_SLAVE) {
            HAL_SPI_ItTransfer(pSPI);
            while (!spi->done) {
            }
            spi->done = 0;
        } else {
            HAL_SPI_PioTransfer(pSPI);
        }

        /* If tx, wait until the FIFO data completely. */
        if (message->sendBuf) {
            ret = SPI_WaitIdle(spi);
            if (ret) {
                HAL_DBG_ERR("%s SPI_WaitIdle error, ret=%d\n", __func__, ret);
            }
        }
    }

    /* Disable SPI when finished. */
    HAL_SPI_Stop(pSPI);

    if (message->csRelease) {
        HAL_SPI_SetCS(pSPI, message->ch, false);
    }

    /* Successful to return message length and fail to return ret. */
    return ret == HAL_OK ? message->length : ret;
}

static int32_t SPI_Transfer(uint8_t id, uint8_t ch, const void *sendBuf, void *recvBuf, uint32_t length)
{
    struct RK_SPI_MESSAGE message;
    struct SPI_DEVICE_CLASS *spi = (struct SPI_DEVICE_CLASS *)gSpiHalDev[id];

    /* initial message */
    message.ch = ch;
    message.sendBuf = sendBuf;
    message.recvBuf = recvBuf;
    message.length = length;
    message.csTake = 1;
    message.csRelease = 1;

    if (spi->dmaCyclicLength) {
        HAL_DBG_ERR("%s failed, DMA cyclic still work, SPI_Stop firstly!\n", __func__);

        return HAL_INVAL;
    }

    if (spi->dmaCyclicPeriod) {
        return SPI_DmaCyclicStart(id, &message);
    }

    return SPI_ReadAndWrite(id, &message);
}

int32_t SPI_Read(uint8_t id, uint8_t ch, void *recvBuf, uint32_t length)
{
    return SPI_Transfer(id, ch, NULL, recvBuf, length);
}

int32_t SPI_Write(uint8_t id, uint8_t ch, const void *sendBuf, uint32_t length)
{
    return SPI_Transfer(id, ch, sendBuf, NULL, length);
}

int32_t SPI_Duplex(uint8_t id, uint8_t ch, const void *sendBuf, void *recvBuf, uint32_t length)
{
    return SPI_Transfer(id, ch, sendBuf, recvBuf, length);
}

int32_t SPI_SendThenSend(uint8_t id, uint8_t ch, const void *sendBuf0, uint32_t len0, const void *sendBuf1, uint32_t len1)
{
    int32_t ret = HAL_OK;
    struct RK_SPI_MESSAGE message;

    /* initial first send message */
    message.ch = ch;
    message.sendBuf = sendBuf0;
    message.recvBuf = NULL;
    message.length = len0;
    message.csTake = 1;
    message.csRelease = 0;

    ret = SPI_ReadAndWrite(id, &message);
    if (ret != len0) {
        ret = HAL_ERROR;

        goto out;
    }

    /* initial second send message */
    message.ch = ch;
    message.sendBuf = sendBuf1;
    message.recvBuf = NULL;
    message.length = len1;
    message.csTake = 0;
    message.csRelease = 1;

    ret = SPI_ReadAndWrite(id, &message);
    if (ret != len1) {
        ret = HAL_ERROR;
    }

out:

    return ret;
}

int32_t SPI_SendThenRecv(uint8_t id, uint8_t ch, const void *sendBuf, uint32_t len0, void *recvBuf, uint32_t len1)
{
    int32_t ret = HAL_OK;
    struct RK_SPI_MESSAGE message;

    /* initial first send message */
    message.ch = ch;
    message.sendBuf = sendBuf;
    message.recvBuf = NULL;
    message.length = len0;
    message.csTake = 1;
    message.csRelease = 0;

    if (SPI_ReadAndWrite(id, &message) != len0) {
        ret = HAL_ERROR;

        goto out;
    }

    /* initial second send message */
    message.ch = ch;
    message.sendBuf = NULL;
    message.recvBuf = recvBuf;
    message.length = len1;
    message.csTake = 0;
    message.csRelease = 1;

    if (SPI_ReadAndWrite(id, &message) != len1) {
        ret = HAL_ERROR;
    }

out:

    return ret;
}

#if defined(HAL_NVIC_MODULE_ENABLED)
static void SPI_IrqHandler(void)
{
    int status;

    status = HAL_SPI_IrqHandler(&s_spi->instance);
    if (status != HAL_BUSY) {
        if (status) {
            HAL_DBG("Irq handle error: %d.\n", status);
        }
        s_spi->done = 1;
    }
}
#elif defined(HAL_GIC_MODULE_ENABLED)
static HAL_Status SPI_IrqHandler(uint32_t irq, void *args)
{
    int status;

    status = HAL_SPI_IrqHandler(&s_spi->instance);
    if (status != HAL_BUSY) {
        if (status) {
            HAL_DBG("Irq handle error: %d.\n", status);
        }
        s_spi->done = 1;
    }

    return HAL_OK;
}
#endif

static void SPI_IrqRegister(struct SPI_DEVICE_CLASS *spi)
{
#if defined(HAL_NVIC_MODULE_ENABLED)
    HAL_NVIC_SetIRQHandler(spi->halDev->irqNum, (NVIC_IRQHandler) & SPI_IrqHandler);
    HAL_NVIC_EnableIRQ(spi->halDev->irqNum);
#elif defined(HAL_GIC_MODULE_ENABLED)
    HAL_IRQ_HANDLER_SetIRQHandler(spi->halDev->irqNum, SPI_IrqHandler, spi);
    HAL_GIC_Enable(spi->halDev->irqNum);
#endif
}

HAL_Status SPI_Init(uint8_t id, uint32_t speed)
{
    struct SPI_DEVICE_CLASS *spi;
    struct RK_SPI_CONFIG config;
    HAL_Status ret;

    if (id >= SPI_DEVICE_MAX || speed > HAL_SPI_MASTER_MAX_SCLK_OUT) {
        HAL_DBG("%s input invalid, id=%d speed=%ld\n", __func__, id, speed);

        return HAL_INVAL;
    }

    memset(&config, 0, sizeof(struct RK_SPI_CONFIG));

    spi = gSpiHalDev[id];
    if (!spi) {
        return HAL_ERROR;
    }
    s_spi = spi;

#if defined(HAL_PL330_MODULE_ENABLED)
#ifdef DMA0_BASE
    spi->dmac = &g_pl330Dev0;
#else
    spi->dmac = &g_pl330Dev;
#endif
#elif defined(HAL_RKDMA_MODULE_ENABLED)
    spi->dmac = RKDMA;
#endif

    if (spi->dmac) {
        DMA_Init(spi->dmac);
    }

    SPI_IrqRegister(spi);

    HAL_SPI_Init(&spi->instance, (uint32_t)spi->halDev->base, spi->halDev->isSlave);

    /* init status */
    spi->done = 0;

    /* Pre-config */
    config.mode |= RK_SPI_MASTER;
    config.dataWidth = 8;
    config.maxHz = speed;
    ret = SPI_Configure(id, &config);
    if (ret) {
        HAL_DBG("%s configure failed, ret=%d\n", __func__, ret);
    }

    return ret;
}

/*************************** SPI TEST ****************************/
/* Test-config */
#define SPI_TEST_ID 1

#define SPI_TEST_SIZE 4096
static uint8_t tx_buf[2 * SPI_TEST_SIZE];
static uint8_t rx_buf[2 * SPI_TEST_SIZE];
static uint8_t *tx;
static uint8_t *rx;

TEST_GROUP(HAL_SPI);

TEST_SETUP(HAL_SPI){
}

TEST_TEAR_DOWN(HAL_SPI){
}

/* SPI test case 0 */
static void SPI_DuplexTest(uint16_t size)
{
    uint32_t i, ret;

    HAL_DBG("SPI%d loop test, size=%d\n", SPI_TEST_ID, size);

    for (i = 0; i < SPI_TEST_SIZE / 4; i++) {
        ((uint32_t *)tx)[i] = (size << 16) | i;
    }
    tx[0] = 0xa5;
    memset(rx, 0, SPI_TEST_SIZE);
    ret = SPI_Duplex(SPI_TEST_ID, 0, (const void *)tx, (void *)rx, size);
    TEST_ASSERT(ret == size);

    for (i = 0; i < size; i++) {
        if (tx[i] != rx[i]) {
            HAL_DBG_ERR("It's a spi loop test, so connecting mosi and miso in advance!\n");
            HAL_DBG_HEX("w:", tx, 4, size / 4);
            HAL_DBG_HEX("r:", rx, 4, size / 4);
            TEST_ASSERT(0);
            break;
        }
    }
}

/* SPI test case 1 */
static void SPI_WriteTest(uint16_t size)
{
    uint32_t i, ret;

    HAL_DBG("SPI%d write test, size=%d\n", SPI_TEST_ID, size);

    for (i = 0; i < SPI_TEST_SIZE / 4; i++) {
        ((uint32_t *)tx)[i] = (size << 16) | i;
    }
    ret = SPI_Write(SPI_TEST_ID, 0, (const void *)tx, size);
    TEST_ASSERT(ret == size);
}

/* SPI test case 2 */
static void SPI_ReadTest(uint16_t size)
{
    uint32_t ret;

    HAL_DBG("SPI%d read test, size=%d\n", SPI_TEST_ID, size);

    memset(rx, 0, SPI_TEST_SIZE);
    ret = SPI_Read(SPI_TEST_ID, 0, (void *)rx, size);

    HAL_DBG_HEX("r:", rx, 4, 4);
    TEST_ASSERT(ret == size);
}

static int SPI_DMACyclicDuplexTest(void)
{
    struct SPI_DEVICE_CLASS *spi = gSpiHalDev[SPI_TEST_ID];
    uint32_t i, size;
    uint32_t period;
    int ret;

    size = 1024; /* DMA cyclic buffer length */
    period = 256; /* DMA cyclic callback for each 256B */

    testDMACyclicTxLoops = 0;
    testDMACyclicRxLoops = 0;

    /* SPI duplex + DMA cyclic mode */
    for (i = 0; i < size / 4; i++) {
        ((uint32_t *)tx)[i] = i;
    }

    ret = SPI_DmaCyclicInit(SPI_TEST_ID, size, period);
    if (ret) {
        HAL_DBG_ERR("%s SPI_Write prepare error, ret=%d\n", __func__, ret);

        return ret;
    }
    ret = SPI_Duplex(SPI_TEST_ID, 0, (const void *)tx, (const void *)rx, size);
    if (ret != size) {
        HAL_DBG_ERR("%s SPI_Duplex error, ret=%d\n", __func__, ret);
    }
    HAL_DelayMs(10);
    ret = SPI_DmaCyclicDeinit(SPI_TEST_ID);
    if (ret) {
        HAL_DBG_ERR("%s SPI_Duplex stop error, ret=%d\n", __func__, ret);
        SPI_DmaCyclicDeinit(SPI_TEST_ID);

        return ret;
    }
    HAL_DBG("DMA cyclic SPI_Duplex callback number wr-rd=%ld-%d\n", testDMACyclicTxLoops, testDMACyclicRxLoops);

    return ret;
}

static int SPI_DMACyclicReadTest(void)
{
    struct SPI_DEVICE_CLASS *spi = gSpiHalDev[SPI_TEST_ID];
    uint32_t i, size;
    uint32_t period;
    int ret;

    size = 1024; /* DMA cyclic buffer length */
    period = 256; /* DMA cyclic callback for each 256B */

    testDMACyclicRxLoops = 0;

    /* SPI read + DMA cyclic mode */
    ret = SPI_DmaCyclicInit(SPI_TEST_ID, size, period);
    if (ret) {
        HAL_DBG_ERR("%s SPI_Read prepare error, ret=%d\n", __func__, ret);

        return ret;
    }
    ret = SPI_Read(SPI_TEST_ID, 0, (void *)rx, size);
    if (ret != size) {
        HAL_DBG_ERR("%s SPI_Read error, ret=%d\n", __func__, ret);
        SPI_DmaCyclicDeinit(SPI_TEST_ID);

        return ret;
    }

    HAL_DelayMs(10);
    ret = SPI_DmaCyclicDeinit(SPI_TEST_ID);
    if (ret) {
        HAL_DBG_ERR("%s SPI_Read stop error, ret=%d\n", __func__, ret);
    }
    HAL_DBG("DMA cyclic SPI_Read callback number=%ld\n", testDMACyclicRxLoops);

    return ret;
}

static int SPI_DMACyclicWriteTest(void)
{
    struct SPI_DEVICE_CLASS *spi = gSpiHalDev[SPI_TEST_ID];
    uint32_t i, size;
    uint32_t period;
    int ret;

    size = 1024; /* DMA cyclic buffer length */
    period = 256; /* DMA cyclic callback for each 256B */

    testDMACyclicTxLoops = 0;

    /* SPI write + DMA cyclic mode */
    for (i = 0; i < size / 4; i++) {
        ((uint32_t *)tx)[i] = i;
    }

    ret = SPI_DmaCyclicInit(SPI_TEST_ID, size, period);
    if (ret) {
        HAL_DBG_ERR("%s SPI_Write prepare error, ret=%d\n", __func__, ret);

        return ret;
    }
    ret = SPI_Write(SPI_TEST_ID, 0, (const void *)tx, size);
    if (ret != size) {
        HAL_DBG_ERR("%s SPI_Write error, ret=%d\n", __func__, ret);
    }
    HAL_DelayMs(10);
    ret = SPI_DmaCyclicDeinit(SPI_TEST_ID);
    if (ret) {
        HAL_DBG_ERR("%s SPI_Write stop error, ret=%d\n", __func__, ret);
        SPI_DmaCyclicDeinit(SPI_TEST_ID);

        return ret;
    }
    HAL_DBG("DMA cyclic SPI_Write callback number=%ld\n", testDMACyclicTxLoops);

    return ret;
}

TEST_GROUP_RUNNER(HAL_SPI){
    HAL_DBG("\n");
    HAL_DBG("%s\n", __func__);
    HAL_DBG("Note:\n");
    HAL_DBG("    dma transfer        : size > HAL_SPI_DMA_SIZE_MIN\n");
    HAL_DBG("    cpu polling transfer: size <= HAL_SPI_DMA_SIZE_MIN\n");
    HAL_DBG("    HAL_SPI_DMA_SIZE_MIN currently equals 512B\n");
    HAL_DBG("    Test SPI%d cs0!!!!\n", SPI_TEST_ID);

    tx = (uint8_t *)(((uintptr_t)&tx_buf + 0x3f) & (~0x3f));
    rx = (uint8_t *)(((uintptr_t)&rx_buf + 0x3f) & (~0x3f));

    SPI_Init(SPI_TEST_ID, ROCKCHIP_SPI_SPEED_DEFAULT);

    HAL_DBG("If loop at \"[HAL INFO] SPI0 loop test, size=1\", check iomux and clock enable\n");
    SPI_DuplexTest(1);
    SPI_DuplexTest(31);
    SPI_DuplexTest(32);
    SPI_DuplexTest(128);
    SPI_DuplexTest(4095);
    SPI_DuplexTest(4096);
    SPI_WriteTest(32);
    SPI_WriteTest(1024);
    SPI_ReadTest(32);
    SPI_ReadTest(1024);

    SPI_DMACyclicDuplexTest();
    SPI_DMACyclicReadTest();
    SPI_DMACyclicWriteTest();
}
#endif
