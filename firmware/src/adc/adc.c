#define _ADC_C

#include "application.h"
#include "adc.h"
#include "../filament/filament.h"
#include "Protocol/protocol.h"

#define PIN_IFIL (ADC_POSINPUT_AIN6)
#define PIN_VFIL (ADC_POSINPUT_AIN7)

static void ADC1_VFIL_Callback(ADC_STATUS status, uintptr_t context);
static void ADC1_IFIL_Callback(ADC_STATUS status, uintptr_t context);

/*
    Tabella conversione Vfil-picco (VuC in N)
    ____________________________
 *  0.5  -  556
 *  1    -  2263
 *  1.5  -  4230
 *  2    -  6275
 *  2.5  -  8281
 *  3    -  10426
 *  3.5  -  12451
 *  4    -  14676
 *  5    -  19104
 *  6    -  23175
 *  7    -  27803
 *  8    -  31775
 *  9    -  35746
 *  10   -  39718
 *  11   -  44286
 *  12   -  48655
 *  13   -  52825
 *  14   -  57195
 *  15   -  59578
 */
void ADC1_VFIL_Callback(ADC_STATUS status, uintptr_t context){
    
    
    // Vfrms =  VFIL / 0.9                                                          -> 0.9 e' il fattore di conversione fra valore medio e valore rms
    // VFIL = N * 1000 * 3.3 / (65536 * 0.248)                                      -> 0.248 è il partitore di resistenze (100K -> 33K )
    // Vfrms (mV) = N * 1000 * 3.3 / (65536 * 0.9 * 0.248) = N * 0.2256
    unsigned short n = ADC1_ConversionResultGet();
    //   ADC_Data.rms_vfil = 600 + (unsigned short) ((float) n * 0.2256);
      
    if(n<556) ADC_Data.rms_vfil = 0;
    else if(n<2363) ADC_Data.rms_vfil = 500 + (n-556)*500 /(2263-556);
    else if(n<4230) ADC_Data.rms_vfil = 1000 + (n-2263)*500 /(4230-2263);
    else if(n<6275) ADC_Data.rms_vfil = 1500 + (n-4230)*500 /(6275-4230);
    else if(n<8281) ADC_Data.rms_vfil = 2000 + (n-6275)*500 /(8281-6275);
    else if(n<10426) ADC_Data.rms_vfil = 2500 + (n-8281)*500 /(10426-8281);
    else if(n<12451) ADC_Data.rms_vfil = 3000 + (n-10426)*500 /(12451-10426);
    else if(n<14676) ADC_Data.rms_vfil = 3500 + (n-14676)*500 /(14676-12451);
    else if(n<19104) ADC_Data.rms_vfil = 4000 + (n-19104)*1000 /(19104-14676);
    else if(n<23175) ADC_Data.rms_vfil = 5000 + (n-23175)*1000 /(23175-19104);
    else if(n<27803) ADC_Data.rms_vfil = 6000 + (n-27803)*1000 /(27803-23175);
    else if(n<31775) ADC_Data.rms_vfil = 7000 + (n-31775)*1000 /(31775-27803);
    else if(n<35746) ADC_Data.rms_vfil = 8000 + (n-35746)*1000 /(35746-31775);
    else if(n<39718) ADC_Data.rms_vfil = 9000 + (n-39718)*1000 /(39718-35746);
    else if(n<44286) ADC_Data.rms_vfil = 10000 + (n-44286)*1000 /(44286-39718);
    else if(n<48655) ADC_Data.rms_vfil = 11000 + (n-48655)*1000 /(48655-44286);
    else if(n<52825) ADC_Data.rms_vfil = 12000 + (n-52825)*1000 /(52825-48655);
    else if(n<57195) ADC_Data.rms_vfil = 13000 + (n-57195)*1000 /(57195-52825);
    else if(n<59578) ADC_Data.rms_vfil = 14000 + (n-59578)*1000 /(59578-57195);
    else  ADC_Data.rms_vfil = 15000;
    
    // Da valore RMS
    ADC_Data.rms_vfil = ((float) ADC_Data.rms_vfil * 0.757);
    
    FilamentMonitorRegister.rms_voltL = (unsigned char) ADC_Data.rms_vfil;
    FilamentMonitorRegister.rms_voltH = (unsigned char) (ADC_Data.rms_vfil>>8);
   
    // Selezione del primo canale di conversione nella catena: IFIL
    ADC1_ChannelSelect( PIN_IFIL, ADC_NEGINPUT_GND );
    ADC1_CallbackRegister(ADC1_IFIL_Callback,0);
    ADC1_ConversionStart();
}

void ADC1_IFIL_Callback(ADC_STATUS status, uintptr_t context){
    
    // IFIL * 0.456 = Vmonitor = N*3.3/65536
    // IFIL = N*3.3/(0.456 * 65536)
    // Irms (mA) = IFIL / 0.9 = N*3.3*1000/(0.456 * 65536 * 0.9) = 0.1227 * N 
    unsigned short n = ADC1_ConversionResultGet();
    ADC_Data.ref_ifil = (unsigned short) ((float) n * 0.1104);
    ADC_Data.rms_ifil =  (unsigned short) ((float) n * 0.1227);
    FilamentMonitorRegister.rms_ifilL = (unsigned char) ADC_Data.rms_ifil;
    FilamentMonitorRegister.rms_ifilH = (unsigned char) (ADC_Data.rms_ifil>>8);
    
    // Cambia canale e va a monitorare la tensione di filamento
    ADC1_ChannelSelect( PIN_VFIL, ADC_NEGINPUT_GND );
    ADC1_CallbackRegister(ADC1_VFIL_Callback,0);
    ADC1_ConversionStart();
    
}


void ADCInit(void){
    
    // INizializzazione conversione canale AD1
    ADC1_Enable();
    
    // Selezione del primo canale di conversione nella catena: IFIL
    ADC1_ChannelSelect( PIN_IFIL, ADC_NEGINPUT_GND );
    ADC1_CallbackRegister(ADC1_IFIL_Callback,0);
    ADC1_ConversionStart();
    
}

void ADC15msCallback(void){
    
}