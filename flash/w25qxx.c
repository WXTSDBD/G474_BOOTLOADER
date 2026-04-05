#include "w25qxx.h"
#include <string.h>   // ���� memcpy �ȣ������Ҫ��

W25QXX_Handle hflash;

uint8_t W25QXX_Init_Device(void)
{
    hflash.hspi = W25QXX_SPI_HANDLE;
    hflash.cs_port = W25QXX_CS_PORT;
    hflash.cs_pin = W25QXX_CS_PIN;
    return W25QXX_Init(&hflash);
}

// ���峬ʱʱ�䣨���룩


/* ˽�к������� */
static uint8_t  SPI_ReadWriteByte(W25QXX_Handle *hflash, uint8_t TxData);
static void     SPI_Read_Bytes(W25QXX_Handle *hflash, uint8_t *pRx, uint16_t len);
static void     SPI_Write_Bytes(W25QXX_Handle *hflash, uint8_t *pTx, uint16_t len);
static void     W25QXX_Write_Page(W25QXX_Handle *hflash, uint8_t *pBuffer, uint32_t WriteAddr, uint16_t NumByteToWrite);
static void     W25QXX_Write_NoCheck(W25QXX_Handle *hflash, uint8_t *pBuffer, uint32_t WriteAddr, uint16_t NumByteToWrite);

/* ˽�л����������������ݴ棩 */
static uint8_t  w25qxx_sector_buf[W25QXX_SECTOR_SIZE];

//--------------------------------------------------------------------------------
// �ײ� SPI ͨ�ţ�HAL ������ģʽ��
//--------------------------------------------------------------------------------
static uint8_t SPI_ReadWriteByte(W25QXX_Handle *hflash, uint8_t TxData)
{
    uint8_t rxdata;
    HAL_StatusTypeDef status = HAL_SPI_TransmitReceive(hflash->hspi, &TxData, &rxdata, 1, W25QXX_TIMEOUT);
    if (status != HAL_OK) {
        // ���������ɷ��� 0 �����Ӵ������
        return 0;
    }
    return rxdata;
}

static void SPI_Read_Bytes(W25QXX_Handle *hflash, uint8_t *pRx, uint16_t len)
{
    // ��������ʱ����Ҫ����ȫ 0xFF �Բ���ʱ��
    uint8_t dummy = 0xFF;
    HAL_SPI_TransmitReceive(hflash->hspi, &dummy, pRx, len, W25QXX_TIMEOUT);
}

static void SPI_Write_Bytes(W25QXX_Handle *hflash, uint8_t *pTx, uint16_t len)
{
    HAL_SPI_Transmit(hflash->hspi, pTx, len, W25QXX_TIMEOUT);
}

//--------------------------------------------------------------------------------
// Ƭѡ���ƺ꣨�򻯴��룩
//--------------------------------------------------------------------------------
#define CS_LOW()   HAL_GPIO_WritePin(hflash->cs_port, hflash->cs_pin, GPIO_PIN_RESET)
#define CS_HIGH()  HAL_GPIO_WritePin(hflash->cs_port, hflash->cs_pin, GPIO_PIN_SET)

//--------------------------------------------------------------------------------
// ��ȡ״̬�Ĵ���
//--------------------------------------------------------------------------------
uint8_t W25QXX_ReadSR(W25QXX_Handle *hflash)
{
    uint8_t byte = 0;
    CS_LOW();
    SPI_ReadWriteByte(hflash, W25X_ReadStatusReg);
    byte = SPI_ReadWriteByte(hflash, 0xFF);
    CS_HIGH();
    return byte;
}

//--------------------------------------------------------------------------------
// д״̬�Ĵ���
//--------------------------------------------------------------------------------
void W25QXX_Write_SR(W25QXX_Handle *hflash, uint8_t sr)
{
    CS_LOW();
    SPI_ReadWriteByte(hflash, W25X_WriteStatusReg);
    SPI_ReadWriteByte(hflash, sr);
    CS_HIGH();
}

//--------------------------------------------------------------------------------
// дʹ��
//--------------------------------------------------------------------------------
void W25QXX_Write_Enable(W25QXX_Handle *hflash)
{
    CS_LOW();
    SPI_ReadWriteByte(hflash, W25X_WriteEnable);
    CS_HIGH();
}

//--------------------------------------------------------------------------------
// д��ֹ
//--------------------------------------------------------------------------------
void W25QXX_Write_Disable(W25QXX_Handle *hflash)
{
    CS_LOW();
    SPI_ReadWriteByte(hflash, W25X_WriteDisable);
    CS_HIGH();
}

//--------------------------------------------------------------------------------
// �ȴ�æ������ʱ��
//--------------------------------------------------------------------------------
void W25QXX_Wait_Busy(W25QXX_Handle *hflash)
{
    uint32_t tick_start = HAL_GetTick();
    while ((W25QXX_ReadSR(hflash) & 0x01) == 0x01) {
        if ((HAL_GetTick() - tick_start) > 500) {  // ��ȴ� 500ms����������һ�� 150ms��
            break;  // ��ʱ�˳�����������
        }
    }
}

//--------------------------------------------------------------------------------
// ��ȡоƬ ID��0x90 ָ�
//--------------------------------------------------------------------------------
uint16_t W25QXX_ReadID(W25QXX_Handle *hflash)
{
    uint16_t Temp = 0;
    CS_LOW();
    SPI_ReadWriteByte(hflash, 0x90);       // �� ID ����
    SPI_ReadWriteByte(hflash, 0x00);        // 24bit ��ַ 0x000000
    SPI_ReadWriteByte(hflash, 0x00);
    SPI_ReadWriteByte(hflash, 0x00);
    Temp  = (uint16_t)SPI_ReadWriteByte(hflash, 0xFF) << 8;
    Temp |= (uint16_t)SPI_ReadWriteByte(hflash, 0xFF);
    CS_HIGH();
    return Temp;
}

//--------------------------------------------------------------------------------
// ��ʼ������ȡ ID ���洢�������ͬʱ��ѡ��֤
//--------------------------------------------------------------------------------
uint8_t W25QXX_Init(W25QXX_Handle *hflash)
{
	
    if (!hflash || !hflash->hspi || !hflash->cs_port) return 1;
    CS_HIGH();  // ȷ�� CS �ߵ�ƽ����ѡ�У�
    HAL_Delay(1);
    hflash->flash_id = W25QXX_ReadID(hflash);
    // ������������� ID ����һ���жϣ����˴�ֻ�Ǵ洢
    return 0;
}

//--------------------------------------------------------------------------------
// ��ȡ����
//--------------------------------------------------------------------------------
void W25QXX_Read(W25QXX_Handle *hflash, uint8_t *pBuffer, uint32_t ReadAddr, uint16_t NumByteToRead)
{
    CS_LOW();
    SPI_ReadWriteByte(hflash, W25X_ReadData);
    SPI_ReadWriteByte(hflash, (uint8_t)(ReadAddr >> 16));
    SPI_ReadWriteByte(hflash, (uint8_t)(ReadAddr >> 8));
    SPI_ReadWriteByte(hflash, (uint8_t)ReadAddr);
    SPI_Read_Bytes(hflash, pBuffer, NumByteToRead);
    CS_HIGH();
}

//--------------------------------------------------------------------------------
// ҳд�루�ڲ�����������ҳ��
//--------------------------------------------------------------------------------
static void W25QXX_Write_Page(W25QXX_Handle *hflash, uint8_t *pBuffer, uint32_t WriteAddr, uint16_t NumByteToWrite)
{
    W25QXX_Write_Enable(hflash);
    CS_LOW();
    SPI_ReadWriteByte(hflash, W25X_PageProgram);
    SPI_ReadWriteByte(hflash, (uint8_t)(WriteAddr >> 16));
    SPI_ReadWriteByte(hflash, (uint8_t)(WriteAddr >> 8));
    SPI_ReadWriteByte(hflash, (uint8_t)WriteAddr);
    SPI_Write_Bytes(hflash, pBuffer, NumByteToWrite);
    CS_HIGH();
    W25QXX_Wait_Busy(hflash);
}

//--------------------------------------------------------------------------------
// �޼���д������Ŀ�������Ѳ������Զ���ҳ��
//--------------------------------------------------------------------------------
static void W25QXX_Write_NoCheck(W25QXX_Handle *hflash, uint8_t *pBuffer, uint32_t WriteAddr, uint16_t NumByteToWrite)
{
    uint16_t pageremain;
    pageremain = W25QXX_PAGE_SIZE - (WriteAddr % W25QXX_PAGE_SIZE);   // ��ǰҳʣ���ֽ�
    if (NumByteToWrite <= pageremain) pageremain = NumByteToWrite;

    while (1) {
        W25QXX_Write_Page(hflash, pBuffer, WriteAddr, pageremain);
        if (NumByteToWrite == pageremain) break;
        else {
            pBuffer += pageremain;
            WriteAddr += pageremain;
            NumByteToWrite -= pageremain;
            if (NumByteToWrite > W25QXX_PAGE_SIZE) pageremain = W25QXX_PAGE_SIZE;
            else pageremain = NumByteToWrite;
        }
    }
}

//--------------------------------------------------------------------------------
// ��������������������ţ��� 0��1��2...��
//--------------------------------------------------------------------------------
void W25QXX_Erase_Sector(W25QXX_Handle *hflash, uint32_t SectorAddr)
{
    uint32_t addr = SectorAddr * W25QXX_SECTOR_SIZE;
    W25QXX_Write_Enable(hflash);
    W25QXX_Wait_Busy(hflash);
    CS_LOW();
    SPI_ReadWriteByte(hflash, W25X_SectorErase);
    SPI_ReadWriteByte(hflash, (uint8_t)(addr >> 16));
    SPI_ReadWriteByte(hflash, (uint8_t)(addr >> 8));
    SPI_ReadWriteByte(hflash, (uint8_t)addr);
    CS_HIGH();
    W25QXX_Wait_Busy(hflash);
}

//--------------------------------------------------------------------------------
// ��Ƭ����
//--------------------------------------------------------------------------------
void W25QXX_Erase_Chip(W25QXX_Handle *hflash)
{
    W25QXX_Write_Enable(hflash);
    W25QXX_Wait_Busy(hflash);
    CS_LOW();
    SPI_ReadWriteByte(hflash, W25X_ChipErase);
    CS_HIGH();
    W25QXX_Wait_Busy(hflash);
}

//--------------------------------------------------------------------------------
// д�����ݣ����Զ�����������ʹ���ڲ���������
//--------------------------------------------------------------------------------
void W25QXX_Write(W25QXX_Handle *hflash, uint8_t *pBuffer, uint32_t WriteAddr, uint16_t NumByteToWrite)
{
    uint32_t secpos;
    uint16_t secoff;
    uint16_t secremain;
    uint16_t i;

    secpos = WriteAddr / W25QXX_SECTOR_SIZE;               // ������ַ
    secoff = WriteAddr % W25QXX_SECTOR_SIZE;               // ������ƫ��
    secremain = W25QXX_SECTOR_SIZE - secoff;               // ��ǰ����ʣ��ռ�

    if (NumByteToWrite <= secremain) secremain = NumByteToWrite;

    while (1) {
        // ���������������ݵ�������
        W25QXX_Read(hflash, w25qxx_sector_buf, secpos * W25QXX_SECTOR_SIZE, W25QXX_SECTOR_SIZE);

        // ����д�����Ƿ�ȫ 0xFF����������Ҫ������
        for (i = 0; i < secremain; i++) {
            if (w25qxx_sector_buf[secoff + i] != 0xFF) break;
        }

        if (i < secremain) {  // ��Ҫ����
            W25QXX_Erase_Sector(hflash, secpos);
            // �������ݺϲ���������
            for (i = 0; i < secremain; i++) {
                w25qxx_sector_buf[secoff + i] = pBuffer[i];
            }
            // д����������
            W25QXX_Write_NoCheck(hflash, w25qxx_sector_buf, secpos * W25QXX_SECTOR_SIZE, W25QXX_SECTOR_SIZE);
        } else {  // ���������ֱ��д��
            W25QXX_Write_NoCheck(hflash, pBuffer, WriteAddr, secremain);
        }

        if (NumByteToWrite == secremain) break;   // д��
        else {
            // ׼����һ������
            secpos++;
            secoff = 0;
            pBuffer += secremain;
            WriteAddr += secremain;
            NumByteToWrite -= secremain;
            if (NumByteToWrite > W25QXX_SECTOR_SIZE) secremain = W25QXX_SECTOR_SIZE;
            else secremain = NumByteToWrite;
        }
    }
}

//--------------------------------------------------------------------------------
// ����ģʽ
//--------------------------------------------------------------------------------
void W25QXX_PowerDown(W25QXX_Handle *hflash)
{
    CS_LOW();
    SPI_ReadWriteByte(hflash, W25X_PowerDown);
    CS_HIGH();
    HAL_Delay(1);   // ���ٵȴ� 3us�������� 1ms ȷ��
}

//--------------------------------------------------------------------------------
// ����
//--------------------------------------------------------------------------------
void W25QXX_WakeUp(W25QXX_Handle *hflash)
{
    CS_LOW();
    SPI_ReadWriteByte(hflash, W25X_ReleasePowerDown);
    CS_HIGH();
    HAL_Delay(1);   // �ȴ� > 3us
}