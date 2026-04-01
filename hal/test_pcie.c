/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * Copyright (c) 2022 Rockchip Electronics Co., Ltd.
 */

#include "hal_bsp.h"
#include "hal_base.h"
#include "unity.h"
#include "unity_fixture.h"

#if defined(HAL_PCIE_MODULE_ENABLED)

#define PCIE_DMA_OFFSET 0x0

#define PCIE_DMA_WR_ENB        0xc
#define PCIE_DMA_WR_CTRL_LO    0x200
#define PCIE_DMA_WR_CTRL_HI    0x204
#define PCIE_DMA_WR_XFERSIZE   0x208
#define PCIE_DMA_WR_SAR_PTR_LO 0x20c
#define PCIE_DMA_WR_SAR_PTR_HI 0x210
#define PCIE_DMA_WR_DAR_PTR_LO 0x214
#define PCIE_DMA_WR_DAR_PTR_HI 0x218
#define PCIE_DMA_WR_WEILO      0x18
#define PCIE_DMA_WR_WEIHI      0x1c
#define PCIE_DMA_WR_DOORBELL   0x10
#define PCIE_DMA_WR_INT_STATUS 0x4c
#define PCIE_DMA_WR_INT_MASK   0x54
#define PCIE_DMA_WR_INT_CLEAR  0x58

#define PCIE_DMA_RD_ENB        0x2c
#define PCIE_DMA_RD_CTRL_LO    0x300
#define PCIE_DMA_RD_CTRL_HI    0x304
#define PCIE_DMA_RD_XFERSIZE   0x308
#define PCIE_DMA_RD_SAR_PTR_LO 0x30c
#define PCIE_DMA_RD_SAR_PTR_HI 0x310
#define PCIE_DMA_RD_DAR_PTR_LO 0x314
#define PCIE_DMA_RD_DAR_PTR_HI 0x318
#define PCIE_DMA_RD_WEILO      0x38
#define PCIE_DMA_RD_WEIHI      0x3c
#define PCIE_DMA_RD_DOORBELL   0x30
#define PCIE_DMA_RD_INT_STATUS 0xa0
#define PCIE_DMA_RD_INT_MASK   0xa8
#define PCIE_DMA_RD_INT_CLEAR  0xac

#define PCIE_CFG_ELBI_APP_OFFSET 0xe00

static struct HAL_PCIE_HANDLE s_pcieHandle;

static int PCIE_WaitForLinkUp(struct HAL_PCIE_HANDLE *pcie)
{
    int retries;

    for (retries = 0; retries < 100000; retries++) {
        if (HAL_PCIE_LinkUp(pcie)) {
            /*
             * We may be here in case of L0 in Gen1. But if EP is capable
             * of Gen2 or Gen3, Gen switch may happen just in this time, but
             * we keep on accessing devices in unstable link status. Given
             * that LTSSM max timeout is 24ms per period, we can wait a bit
             * more for Gen switch.
             */
            HAL_DelayMs(50);
            printf("PCIe Link up, LTSSM is 0x%lx\n", HAL_PCIE_GetLTSSM(pcie));

            return 0;
        }
        printf("PCIe Linking... LTSSM is 0x%lx\n", HAL_PCIE_GetLTSSM(pcie));
        HAL_DelayMs(20);
    }
    printf("PCIe Link failed, LTSSM is 0x%lx\n", HAL_PCIE_GetLTSSM(pcie));
    HAL_DelayMs(20);

    return -1;
}

static int PCIE_WaitForDmaFinished(struct HAL_PCIE_HANDLE *pcie, struct DMA_TABLE *cur)
{
    union PCIE_DMA_INT_STATUS status;
    int us = 0xFFFFFFFF;
    enum PCIE_DMA_RESULT ret;

    while (us--) {
        status = HAL_PCIE_GetDmaStatusRaw(pcie, cur->chn, cur->dir);
        ret = HAL_PCIE_CheckDmaStatus(pcie, cur->chn, status);
        if (ret == PCIE_DMA_OK) {
            return 0;
        } else if (ret == PCIE_DMA_FAIL) {
            return -1;
        }
        HAL_CPUDelayUs(1);
    }

    return -1;
}

static int PCIE_Init(struct HAL_PCIE_HANDLE *pcie, struct HAL_PCIE_DEV *dev)
{
    int ret;

    HAL_PCIE_Init(pcie, dev);

    ret = PCIE_WaitForLinkUp(pcie);
    if (ret) {
        return ret;
    }

    return 0;
}

static HAL_Status PCIE_INTxIsr(uint32_t irq, void *args)
{
    printf("%s trigger, please impletment the INTx int clear function\n", __func__);
    /* to-do */

    return HAL_OK;
}

static HAL_Status PCIE_SYSIsr(uint32_t irq, void *args)
{
    struct HAL_PCIE_HANDLE *pcie = &s_pcieHandle;
    uint32_t elbi_reg;
    uint32_t chn, reg;
    int ret;

    /* ELBI helper, only check the valid bits, and discard the rest interrupts */
    reg = HAL_PCIE_GetELBI(pcie, 0);
    printf("%s trigger, elbi=%x\n", __func__, reg);
    ret = HAL_PCIE_GetMiscStatus(pcie);
    printf("%s trigger, misc=%x\n", __func__, reg);

    return HAL_OK;
}

static void PCIE_StartWiredDmaRead(struct HAL_PCIE_HANDLE *pcie, struct DMA_TABLE *cur, int ctrOffset)
{
    HAL_PCI_WriteConfigWord(pcie->dev->cfgBase, PCIE_DMA_OFFSET + PCIE_DMA_RD_ENB, cur->enb.asdword);
    HAL_PCI_WriteConfigWord(pcie->dev->cfgBase, ctrOffset + PCIE_DMA_RD_CTRL_LO, cur->ctxReg.ctrllo.asdword);
    HAL_PCI_WriteConfigWord(pcie->dev->cfgBase, ctrOffset + PCIE_DMA_RD_CTRL_HI, cur->ctxReg.ctrlhi.asdword);
    HAL_PCI_WriteConfigWord(pcie->dev->cfgBase, ctrOffset + PCIE_DMA_RD_XFERSIZE, cur->ctxReg.xfersize);
    HAL_PCI_WriteConfigWord(pcie->dev->cfgBase, ctrOffset + PCIE_DMA_RD_SAR_PTR_LO, cur->ctxReg.sarptrlo);
    HAL_PCI_WriteConfigWord(pcie->dev->cfgBase, ctrOffset + PCIE_DMA_RD_SAR_PTR_HI, cur->ctxReg.sarptrhi);
    HAL_PCI_WriteConfigWord(pcie->dev->cfgBase, ctrOffset + PCIE_DMA_RD_DAR_PTR_LO, cur->ctxReg.darptrlo);
    HAL_PCI_WriteConfigWord(pcie->dev->cfgBase, ctrOffset + PCIE_DMA_RD_DAR_PTR_HI, cur->ctxReg.darptrhi);
    HAL_PCI_WriteConfigWord(pcie->dev->cfgBase, PCIE_DMA_OFFSET + PCIE_DMA_RD_DOORBELL, cur->start.asdword);
}

static void PCIE_StartWiredDmaWrite(struct HAL_PCIE_HANDLE *pcie, struct DMA_TABLE *cur, int ctrOffset)
{
    HAL_PCI_WriteConfigWord(pcie->dev->cfgBase, PCIE_DMA_OFFSET + PCIE_DMA_WR_ENB, cur->enb.asdword);
    HAL_PCI_WriteConfigWord(pcie->dev->cfgBase, ctrOffset + PCIE_DMA_WR_CTRL_LO, cur->ctxReg.ctrllo.asdword);
    HAL_PCI_WriteConfigWord(pcie->dev->cfgBase, ctrOffset + PCIE_DMA_WR_CTRL_HI, cur->ctxReg.ctrlhi.asdword);
    HAL_PCI_WriteConfigWord(pcie->dev->cfgBase, ctrOffset + PCIE_DMA_WR_XFERSIZE, cur->ctxReg.xfersize);
    HAL_PCI_WriteConfigWord(pcie->dev->cfgBase, ctrOffset + PCIE_DMA_WR_SAR_PTR_LO, cur->ctxReg.sarptrlo);
    HAL_PCI_WriteConfigWord(pcie->dev->cfgBase, ctrOffset + PCIE_DMA_WR_SAR_PTR_HI, cur->ctxReg.sarptrhi);
    HAL_PCI_WriteConfigWord(pcie->dev->cfgBase, ctrOffset + PCIE_DMA_WR_DAR_PTR_LO, cur->ctxReg.darptrlo);
    HAL_PCI_WriteConfigWord(pcie->dev->cfgBase, ctrOffset + PCIE_DMA_WR_DAR_PTR_HI, cur->ctxReg.darptrhi);
    HAL_PCI_WriteConfigWord(pcie->dev->cfgBase, ctrOffset + PCIE_DMA_WR_WEILO, cur->weilo.asdword);
    HAL_PCI_WriteConfigWord(pcie->dev->cfgBase, PCIE_DMA_OFFSET + PCIE_DMA_WR_DOORBELL, cur->start.asdword);
}

HAL_Status PCIE_StartWiredDma(struct HAL_PCIE_HANDLE *pcie, struct DMA_TABLE *table)
{
    int dir = table->dir;
    int chn = table->chn;
    int ctrOffset = PCIE_DMA_OFFSET + chn * 0x200;

    /* Using EP DMA, so invert the direction. */
    if (dir == DMA_FROM_BUS) {
        PCIE_StartWiredDmaWrite(pcie, table, ctrOffset);
    } else if (dir == DMA_TO_BUS) {
        PCIE_StartWiredDmaRead(pcie, table, ctrOffset);
    }

    return HAL_OK;
}

static int PCIE_RaiseELBI(struct HAL_PCIE_HANDLE *pcie, uint32_t num)
{
    uint32_t index, off;
    int32_t i, gap_us = 100;
    uint32_t val;
    int32_t ret;

    index = num / 16;
    off = num % 16;

    ret = HAL_PCI_WriteConfigDWord(pcie->dev->cfgBase, PCIE_CFG_ELBI_APP_OFFSET + 4 * index, (1 << (off + 16)) | (1 << off));

    return ret;
}

/*************************** PCIe DRIVER ****************************/

#define __PCIE_RawWriteB(v, a) (*(volatile unsigned char *)(a) = (v))
#define __PCIE_RawWriteQ(v, a) (*(volatile unsigned long long *)(a) = (v))

#define __PCIE_RawReadB(a) (*(volatile unsigned char *)(a))
#define __PCIE_RawReadQ(a) (*(volatile unsigned long long *)(a))

static void PCIE_MemcpyFromIo(void *to, const volatile void *from, size_t count)
{
    while (count && !HAL_IS_ALIGNED((unsigned long)from, 8)) {
        *(uint8_t *)to = __PCIE_RawReadB(from);
        from++;
        to++;
        count--;
    }

#if defined(HAL_AP_CORE) && defined(HAL_DCACHE_MODULE_ENABLED)
    while (count >= 8) {
        *(uint64_t *)to = __PCIE_RawReadQ(from);
        from += 8;
        to += 8;
        count -= 8;
    }
#endif

    while (count) {
        *(uint8_t *)to = __PCIE_RawReadB(from);
        from++;
        to++;
        count--;
    }
}

static void PCIE_MemcpyToIo(volatile void *to, const void *from, size_t count)
{
    while (count && !HAL_IS_ALIGNED((unsigned long)to, 8)) {
        __PCIE_RawWriteB(*(uint8_t *)from, to);
        from++;
        to++;
        count--;
    }

#if defined(HAL_AP_CORE) && defined(HAL_DCACHE_MODULE_ENABLED)
    while (count >= 8) {
        __PCIE_RawWriteQ(*(uint64_t *)from, to);
        from += 8;
        to += 8;
        count -= 8;
    }
#endif

    while (count) {
        __PCIE_RawWriteB(*(uint8_t *)from, to);
        from++;
        to++;
        count--;
    }
}

static void PCIE_MemSetIo(volatile void *dst, int c, size_t count)
{
    uint64_t temp = (uint8_t)c;

    temp |= temp << 8;
    temp |= temp << 16;
    temp |= temp << 32;

    while (count && !HAL_IS_ALIGNED((unsigned long)dst, 8)) {
        __PCIE_RawWriteB(c, dst);
        dst++;
        count--;
    }

    while (count >= 8) {
        __PCIE_RawWriteQ(temp, dst);
        dst += 8;
        count -= 8;
    }

    while (count) {
        __PCIE_RawWriteB(c, dst);
        dst++;
        count--;
    }
}

#define memset_io(a, b, c)     PCIE_MemSetIo((a), (b), (c))
#define memcpy_fromio(a, b, c) PCIE_MemcpyFromIo((a), (b), (c))
#define memcpy_toio(a, b, c)   PCIE_MemcpyToIo((a), (b), (c))

/*************************** PCIe TEST ****************************/

#define TEST_PCIE_DMA_BUS_ADDR   0x3C000000 /**< refer to the brief of hal_pcie_dma.h struct DMA_TABLE param @bus */
#define TEST_PCIE_DMA_LOCAL_ADDR 0x3C000000 /**< refer to the brief of hal_pcie_dma.h struct DMA_TABLE param @local */
#define TEST_PCIE_DMA_SIZE       0x1000 /**< refer to the brief of hal_pcie_dma.h struct DMA_TABLE param @bufSize */
#define TEST_PCIE_DMA_CHAN       0 /**< refer to the brief of hal_pcie_dma.h struct DMA_TABLE param @chn */

#define TEST_DEVICE              PCI_BDF(0x01, 0x00, 0x00) /**< Valid for rc, reset PCIe bdf according to the actual device */
#define TEST_DEVICE_BAR_CPU_ADDR 0xF0200000 /**< Valid for rc, reset PCIe bus according to the actual device */
#define TEST_DEVICE_TEST_SIZE    0x100

TEST_GROUP(HAL_PCIE);

TEST_SETUP(HAL_PCIE){
}

TEST_TEAR_DOWN(HAL_PCIE){
}

/* PCIe test case 0 */
TEST(HAL_PCIE, PCIeCPUSimpleTest){
    uint32_t cfg = s_pcieHandle.dev->cfgBase;
    void *bar = (void *)TEST_DEVICE_BAR_CPU_ADDR;
    uint32_t vid, did, class, val;
    uint32_t buf[TEST_DEVICE_TEST_SIZE];
    uint32_t len = TEST_DEVICE_TEST_SIZE;
    int index;

    printf("PCIe CPU test:");
    printf("check the bdf of TEST_DEVICE first, change it if need!\n");

    index = HAL_PCIE_OutboundConfigCFG0(&s_pcieHandle, TEST_DEVICE, 0x100000);
    printf("cfg address=%lx, atu_index=%d\n", cfg, index);
    HAL_PCI_ReadConfigWord(cfg, PCI_VENDOR_ID, &vid);
    HAL_PCI_ReadConfigWord(cfg, PCI_DEVICE_ID, &did);

    printf("bar address=%p\n", bar);
    printf(" - cfg read: VID=%lx\n", vid);
    printf(" - cfg read: DID=%lx\n", did);
    HAL_PCI_ReadConfigDWord(cfg, PCI_CLASS_REVISION, &class);
    printf(" - cfg read: Class=%lx\n", class);
    HAL_PCI_ReadConfigByte(cfg, PCI_CLASS_DEVICE, &class);
    printf(" - cfg read: Class device=%lx\n", class);
    HAL_PCI_ReadConfigByte(cfg, PCI_CLASS_CODE, &class);
    printf(" - cfg read: Class code=%lx\n", class);
    HAL_PCI_ReadConfigDWord(cfg, 0x10, &val);
    printf(" - cfg read: Bar0=%lx\n", val);
    HAL_PCI_ReadConfigDWord(cfg, 0x14, &val);
    printf(" - cfg read: Bar1=%lx\n", val);
    HAL_PCI_ReadConfigDWord(cfg, 0x18, &val);
    printf(" - cfg read: Bar2=%lx\n", val);
    HAL_PCI_ReadConfigDWord(cfg, 0x1C, &val);
    printf(" - cfg read: Bar3=%lx\n", val);
    HAL_PCI_ReadConfigDWord(cfg, 0x20, &val);
    printf(" - cfg read: Bar4=%lx\n", val);
    HAL_PCI_ReadConfigDWord(cfg, 0x24, &val);
    printf(" - cfg read: Bar5=%lx\n", val);

    printf(" - bar memory operation test\n");
    memset(buf, 0, len);
    memcpy_fromio(buf, bar, len);
    HAL_DBG_HEX("memcpy_fromio:", buf, 4, 0x10);

    memset_io(bar, 0xa5, len);
    memset(buf, 0, len);
    memcpy_fromio(buf, bar, len);
    HAL_DBG_HEX("memset_io:", buf, 4, 0x10);

    memset(buf, 0x5a, len);
    memcpy_toio(bar, buf, len);
    memset(buf, 0, len);
    memcpy_fromio(buf, bar, len);
    HAL_DBG_HEX("memcpy_toio:", buf, 4, 0x10);
}

/*
 * PCIe test case 1:
 * Check if TEST_PCIE_DMA_BUS_ADDR/TEST_PCIE_DMA_LOCAL_ADDR is a supported
 * memory address and has it been well mapped by the MMU?
 */
TEST(HAL_PCIE, PCIeDMASimpleTest){
    struct DMA_TABLE table;
    int ret;

    printf("PCIe DMA Test\n");

    /* DMA write test */
    memset(&table, 0, sizeof(struct DMA_TABLE));
    HAL_DCACHE_CleanByRange(TEST_PCIE_DMA_LOCAL_ADDR, TEST_PCIE_DMA_SIZE);
    table.bufSize = TEST_PCIE_DMA_SIZE;
    table.bus = TEST_PCIE_DMA_BUS_ADDR;
    table.local = TEST_PCIE_DMA_LOCAL_ADDR;
    table.chn = TEST_PCIE_DMA_CHAN;
    table.dir = DMA_TO_BUS;

    HAL_PCIE_ConfigDma(&s_pcieHandle, &table);
    HAL_PCIE_StartDma(&s_pcieHandle, &table);
    ret = PCIE_WaitForDmaFinished(&s_pcieHandle, &table);
    TEST_ASSERT(ret == 0);
    printf("PCIe DMA wr success\n");

    /* DMA read test */
    memset(&table, 0, sizeof(struct DMA_TABLE));
    HAL_DCACHE_CleanByRange(TEST_PCIE_DMA_LOCAL_ADDR, TEST_PCIE_DMA_SIZE);
    table.bufSize = TEST_PCIE_DMA_SIZE;
    table.bus = TEST_PCIE_DMA_BUS_ADDR;
    table.local = TEST_PCIE_DMA_LOCAL_ADDR;
    table.chn = TEST_PCIE_DMA_CHAN;
    table.dir = DMA_FROM_BUS;

    HAL_PCIE_ConfigDma(&s_pcieHandle, &table);
    HAL_PCIE_StartDma(&s_pcieHandle, &table);
    ret = PCIE_WaitForDmaFinished(&s_pcieHandle, &table);
    HAL_DCACHE_InvalidateByRange(TEST_PCIE_DMA_LOCAL_ADDR, TEST_PCIE_DMA_SIZE);
    TEST_ASSERT(ret == 0);
    printf("PCIe DMA rd success\n");
}

/* PCIe test case 2 */
TEST(HAL_PCIE, PCIeDMASimpleTestWiredDMA){
    struct DMA_TABLE table;
    int ret;

    printf("PCIe Wired DMA Test\n");

    /* DMA write test */
    memset(&table, 0, sizeof(struct DMA_TABLE));
    HAL_DCACHE_CleanByRange(TEST_PCIE_DMA_LOCAL_ADDR, TEST_PCIE_DMA_SIZE);
    table.bufSize = TEST_PCIE_DMA_SIZE;
    table.bus = TEST_PCIE_DMA_BUS_ADDR;
    table.local = TEST_PCIE_DMA_LOCAL_ADDR;
    table.chn = TEST_PCIE_DMA_CHAN;
    table.dir = DMA_TO_BUS;

    HAL_PCIE_ConfigDma(&s_pcieHandle, &table);
    PCIE_StartWiredDma(&s_pcieHandle, &table);
    ret = PCIE_WaitForDmaFinished(&s_pcieHandle, &table);
    TEST_ASSERT(ret == 0);
    printf("PCIe DMA wr success\n");

    /* DMA read test */
    memset(&table, 0, sizeof(struct DMA_TABLE));
    HAL_DCACHE_CleanByRange(TEST_PCIE_DMA_LOCAL_ADDR, TEST_PCIE_DMA_SIZE);
    table.bufSize = TEST_PCIE_DMA_SIZE;
    table.bus = TEST_PCIE_DMA_BUS_ADDR;
    table.local = TEST_PCIE_DMA_LOCAL_ADDR;
    table.chn = TEST_PCIE_DMA_CHAN;
    table.dir = DMA_FROM_BUS;

    HAL_PCIE_ConfigDma(&s_pcieHandle, &table);
    PCIE_StartWiredDma(&s_pcieHandle, &table);
    ret = PCIE_WaitForDmaFinished(&s_pcieHandle, &table);
    HAL_DCACHE_InvalidateByRange(TEST_PCIE_DMA_LOCAL_ADDR, TEST_PCIE_DMA_SIZE);
    TEST_ASSERT(ret == 0);
    printf("PCIe DMA rd success\n");
}

/* PCIe test case 3 */
TEST(HAL_PCIE, PCIeEPCPUSimpleTest){
    uint32_t cfg = s_pcieHandle.dev->cfgBase;
    void *bar = (void *)TEST_DEVICE_BAR_CPU_ADDR;
    uint32_t vid, did, class, val;
    uint32_t buf[TEST_DEVICE_TEST_SIZE];
    uint32_t len = TEST_DEVICE_TEST_SIZE;
    int index;

    printf("PCIe EP CPU test:");

    HAL_PCIE_OutboundConfig(&s_pcieHandle, 0, PCIE_ATU_TYPE_MEM, s_pcieHandle.dev->cfgBase, 0x3c000000, 0x100000);

    printf(" - cpu memory operation test\n");
    memset(buf, 0, len);
    memcpy_fromio(buf, bar, len);
    HAL_DBG_HEX("memcpy_fromio:", buf, 4, 0x10);

    memset_io(bar, 0xa5, len);
    memset(buf, 0, len);
    memcpy_fromio(buf, bar, len);
    HAL_DBG_HEX("memset_io:", buf, 4, 0x10);

    memset(buf, 0x5a, len);
    memcpy_toio(bar, buf, len);
    memset(buf, 0, len);
    memcpy_fromio(buf, bar, len);
    HAL_DBG_HEX("memcpy_toio:", buf, 4, 0x10);
}

/* PCIe test case 4 */
TEST(HAL_PCIE, PCIeDMASimpleTestRaiseELBI){
    printf("PCIe Raise ELBI IRQ Test\n");

    PCIE_RaiseELBI(&s_pcieHandle, 0);
}

/* PCIe test case 5 */
TEST(HAL_PCIE, PCIeDMASimpleTestRaiseMSI){
    printf("PCIe Raise ELBI IRQ Test\n");

    HAL_PCIE_RaiseMSI(&s_pcieHandle, 0);
}

TEST_GROUP_RUNNER(HAL_PCIE){
    int ret;

    printf("PCIe RC Test\n");

    /* Contorller initial */
#if defined(SOC_RK1820)
    ret = PCIE_Init(&s_pcieHandle, &g_pcie1Dev);
#else
    ret = PCIE_Init(&s_pcieHandle, &g_pcieDev);
#endif
    TEST_ASSERT(ret == 0);

#ifdef HAL_IRQ_HANDLER_MODULE_ENABLED
    HAL_IRQ_HANDLER_SetIRQHandler(s_pcieHandle.dev->legacyIrqNum, PCIE_INTxIsr, NULL);
    HAL_GIC_Enable(s_pcieHandle.dev->legacyIrqNum);
    HAL_PCIE_EnableLegacyINTx(&s_pcieHandle, 0);

    HAL_IRQ_HANDLER_SetIRQHandler(s_pcieHandle.dev->sysIrqNum, PCIE_SYSIsr, NULL);
    HAL_GIC_Enable(s_pcieHandle.dev->sysIrqNum);
#endif

    /* Waitting for device config well, or optimize the logic through other handshakes */
    printf("Adding 100ms delay for waiting device ready\n");
    HAL_DelayMs(100);

    /* Device function driver */
    HAL_PCI_EnableDevice(s_pcieHandle.dev->cfgBase);
    HAL_PCI_EnableLegacyINTx(s_pcieHandle.dev->cfgBase);

    /* Device common test */
    RUN_TEST_CASE(HAL_PCIE, PCIeCPUSimpleTest);

    /* RK RC controller special test when it support DMA */
    if (0) {
        RUN_TEST_CASE(HAL_PCIE, PCIeDMASimpleTest);
    }

    /* Device pcie_rkep special test */
    if (0) {
        RUN_TEST_CASE(HAL_PCIE, PCIeDMASimpleTestWiredDMA);
        RUN_TEST_CASE(HAL_PCIE, PCIeDMASimpleTestRaiseELBI);
    }
}

TEST_GROUP_RUNNER(HAL_PCIE_EP){
    int ret;

    printf("PCIe EP Test\n");

#if defined(SOC_RK1820)
    ret = PCIE_Init(&s_pcieHandle, &g_pcie0Dev);
#else
    ret = PCIE_Init(&s_pcieHandle, &g_pcieDev);
#endif

    TEST_ASSERT(ret == 0);

#ifdef HAL_IRQ_HANDLER_MODULE_ENABLED
    HAL_IRQ_HANDLER_SetIRQHandler(s_pcieHandle.dev->sysIrqNum, PCIE_SYSIsr, NULL);
    HAL_GIC_Enable(s_pcieHandle.dev->sysIrqNum);
    /* Enable client elbi interrupt */
    HAL_PCIE_EnableELBIIndex0(&s_pcieHandle);
#endif

    /* Waitting for device config well, or optimize the logic through other handshakes */
    printf("Adding 100ms delay for waiting device ready\n");
    HAL_DelayMs(100);

    /* RK RC common test */
    RUN_TEST_CASE(HAL_PCIE, PCIeEPCPUSimpleTest);
    RUN_TEST_CASE(HAL_PCIE, PCIeDMASimpleTest);
    RUN_TEST_CASE(HAL_PCIE, PCIeDMASimpleTestRaiseMSI);
}

#endif
