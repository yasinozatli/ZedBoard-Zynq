
#include <stdio.h>
#include "platform.h"
#include "xil_types.h"
#include "xdmaps.h"
#include "xscugic.h"
#include "xstatus.h"
#include "xparameters.h"
#include "xtime_l.h"
#include "xil_printf.h"

#define TRANSFER_SIZE 512
#define SRC_DDR_MEMORY XPAR_PS7_DDR_0_S_AXI_BASEADDR+0x00200000

#define INTC_DEVICE_ID XPAR_SCUGIC_0_DEVICE_ID
#define INTC_BASEADDR XPAR_PS7_SCUGIC_0_BASEADDR

#define DMA0_ID XPAR_XDMAPS_1_DEVICE_ID

static XScuGic Intc;
XDmaPs Dma;

unsigned char Src[TRANSFER_SIZE];
unsigned char Dst_BRAM[TRANSFER_SIZE]__attribute__((section(".bram")));

XDmaPs_Config *DmaCfg;
XDmaPs_Cmd DmaCmd = {
	.ChanCtrl = {
		.SrcBurstSize = 4,
		.SrcBurstLen = 4,
		.SrcInc = 1,
		.DstBurstSize = 4,
		.DstBurstLen = 4,
		.DstInc = 1,
	},
};

unsigned int Channel = 0;
int Status = 0;
int i = 0;

int Done = 0;
int Error = 0;

int SetupInterruptSystem(XScuGic *GicInstancePtr,XDmaPs *DmaPtr);

void DmaDoneHandler(unsigned int Channel,XDmaPs_Cmd *DmaCmd,void *CallbackRef);

void DmaFaultHandler(unsigned int Channel,XDmaPs_Cmd *DmaCmd,void *CallbackRef);

int main()
{
    init_platform();

	Status = SetupInterruptSystem(&Intc,&Dma);
	if (Status != XST_SUCCESS) {
		xil_printf("SetupInterruptSystem failed\r\n");
		return XST_FAILURE;
	}

	XDmaPs_ResetManager(&Dma);
	XDmaPs_ResetChannel(&Dma,Channel);

	// Setup DMA Controller
	DmaCfg = XDmaPs_LookupConfig(DMA0_ID);
	if (!DmaCfg) {
		xil_printf("Lookup DMAC %d failed\r\n", DMA0_ID);
		return XST_FAILURE;
	}

	Status = XDmaPs_CfgInitialize(&Dma,DmaCfg,DmaCfg->BaseAddress);

	if (Status) {
		xil_printf("XDmaPs_CfgInitialize failed\r\n");
		return XST_FAILURE;
	}

	XDmaPs_SetDoneHandler(&Dma,0,DmaDoneHandler,(void*)0);
	XDmaPs_SetFaultHandler(&Dma,DmaFaultHandler,(void*)0);

	DmaCmd.BD.SrcAddr = (u32)Src;
	DmaCmd.BD.DstAddr = (u32)Dst_BRAM;

    for (i=0;i<TRANSFER_SIZE;i++)
    {
    	Src[i] = 7;
    }

    for (i=0;i<TRANSFER_SIZE;i++)
    {
    	Dst_BRAM[i] = Src[i];
    }

	Done = 0;
	Status = XDmaPs_Start(&Dma, Channel, &DmaCmd, 0);

	if (Status == XST_SUCCESS)
	{
		while (Done == 0);
	}

    cleanup_platform();
    return 0;
}

int SetupInterruptSystem(XScuGic *GicInstancePtr,XDmaPs *DmaPtr)
{
	XScuGic_Config *IntcConfig;

	Xil_ExceptionInit();

	// initialize the interrupt control driver so that it is ready to use
	IntcConfig = XScuGic_LookupConfig(INTC_DEVICE_ID);
	Status = XScuGic_CfgInitialize(GicInstancePtr, IntcConfig, IntcConfig->CpuBaseAddress);
	if (Status != XST_SUCCESS) return XST_FAILURE;

	// Connect the interrupt controller interrupt handler to the hardware interrupt handling logic in the processor
	Xil_ExceptionRegisterHandler(XIL_EXCEPTION_ID_INT, (Xil_ExceptionHandler)XScuGic_InterruptHandler, GicInstancePtr);

	// Connect the device driver handler that will be called when an interrupt for the device occurs
	// The handler defined above performs the specific interrupt processing for the device

	// Connect the Fault ISR
	Status = XScuGic_Connect(GicInstancePtr,XPAR_XDMAPS_0_FAULT_INTR,(Xil_InterruptHandler)XDmaPs_FaultISR,(void *)DmaPtr);
	if (Status != XST_SUCCESS) return XST_FAILURE;

	// Connect the Done ISR for channel 0 of DMA 0
	Status = XScuGic_Connect(GicInstancePtr,XPAR_XDMAPS_0_DONE_INTR_0,(Xil_InterruptHandler)XDmaPs_DoneISR_0,(void *)DmaPtr);
	if (Status != XST_SUCCESS) return XST_FAILURE;

	// Enable the interrupt for the device
	XScuGic_Enable(GicInstancePtr, XPAR_XDMAPS_0_DONE_INTR_0);

	Xil_ExceptionEnable();

	// enable interrupts in the processor
	Xil_ExceptionEnableMask(XIL_EXCEPTION_IRQ);

	return XST_SUCCESS;
}

void DmaDoneHandler(unsigned int Channel,
		    XDmaPs_Cmd *DmaCmd,
		    void *CallbackRef)
{
  	Done = 1;
}

void DmaFaultHandler(unsigned int Channel,
		     XDmaPs_Cmd *DmaCmd,
		     void *CallbackRef)
{
	Error = 1;
}
