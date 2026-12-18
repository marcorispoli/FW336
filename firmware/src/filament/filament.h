#ifndef _FILAMENT_H    
#define _FILAMENT_H

#include "definitions.h"  
#include "application.h"  

#undef ext
#undef ext_static

#ifdef _FILAMENT_C
    #define ext
    #define ext_static static 
#else
    #define ext extern
    #define ext_static extern
#endif


#define DAC_CALIB_REFERENCE         1165 //!< DAC Initial Reference during calibration process
#define FIL_CALIB_REFERENCE         2000 //!< Current Reference in mA
#define MAX_DAC_REFERENCE           2500 //!< Maximum dac accepted fo the calibration 

#define KEEPING_CURRENT             2000 //!< The RMS current for the Keeping mode
#define KEEPING_CURRENT_HIGH        3000 //!< The Keeping measured reference current causing a Fault condition 
#define KEEPING_CURRENT_AUTO_HIGH   2050 //!< La corrente RMS per la modalità Mantenimento
#define KEEPING_CURRENT_AUTO_LOW    1950 //!< La corrente RMS per la modalità Mantenimento

#define INITIAL_WARMUP_CURRENT_ma   500  //!< The initial value of the ramp current if the filament is off
#define CURRENT_RAMP                30   //!< 2000 mA in 1 second
#define ABSOLUTE_RMS_CURRENT        5000 //!< This is the absolute maximum current allowable
//#define DETECTION_CURRENT           1000  //!< This is the current applied to the detecting filament

typedef enum filstat{
    FILSTAT_OFF = 0,		//!< The filament is off
    FILSTAT_PROCESSING,     //!< The filament is switching and selcting the focus 
    FILSTAT_KEEPING,		//!< The filament is in keeping mode
    FILSTAT_TARGET,         //!< The filament is at the target current (with timeout))    
}FILSTAT_t;

typedef enum filcmd{    
    FILCMD_NONE = 0,        //!< No pending command sequence
    FILCMD_TARGET,         //!< The filament is executing a Target Current sequence
    FILCMD_KEEPING,         //!< The filament is executing a KEEPING sequence   
    FILCMD_DETECTION,       //!< The filament is executing the detection procedure
            
}FILCMD_t;

typedef enum filcode_struct{
    FILSEL_AS=0, //!< Filament A Small
    FILSEL_AL, //!< Filament A Large        
    FILSEL_BS, //!< Filament B Small 
    FILSEL_BL,  //!< Filament B Large             
}FILCODE_t;

typedef struct fildgn_struct{     
    unsigned char  detected:1;     
    unsigned char  max_current:1;        
    unsigned char  high_current:1;    
    unsigned char  filament_open:1;
    unsigned char  low_current:1;
    unsigned char  spare:3;    
}FILDGN_t;

typedef struct focus{    
    FILDGN_t     status;    //!< This is the status of the focus 
    
    
}FOCUS_t;

typedef struct calib_struct{    
    bool         calibration_error; //!< The DAC is tool high for the current calibration
    
    // Sezione dedicata alla calibrazione
    unsigned short dac;  //!< Higher dac value in calibration
    unsigned short fil;  //!< Higher filament value in calibration
    unsigned short max_target_current;//!< This is the maximum target current selectable with this calibration
    unsigned short current_resolution;//!< This is the maximum target current selectable with this calibration
    
    unsigned short selected_ref_dac;
    unsigned short selected_ref_current;
}CALIB_t;

typedef struct filseq{
    FILCODE_t focus; 
    unsigned char  step;
    unsigned char  delay;
    unsigned short target_current; 
    unsigned short timeout_ms;
}FILSEQ_t;

typedef struct sync_struct{
    bool synch_mode;
    bool synch_out; //!< Target Current Activated
    bool synch_in;  //!< Request for target current activation
    unsigned short target_current_ma; //!< This is the target current requested by the synch mode
    unsigned short target_tmo_ms; //!< This is the target timeout
    bool target_command_executed;//!< This is tru if a synch has been execued
}_SYNC_t;

typedef struct filament_struct{
    FILSTAT_t status;
    FILCODE_t focus_selected; 
    FOCUS_t   focus_data[4];
    CALIB_t   calibration;
    FILCMD_t  command;
    FILSEQ_t  sequence;
    _SYNC_t   sync;
   
}_FILAMENT_t;


ext  _FILAMENT_t FIL_Data;

/**
 * Module Initialization
 */
ext void FilamentInit (void);

#define VREF_SHTD     0x00
#define VREF_RUN      0x10
#define VREF_GAINx1   0x20
#define VREF_GAINx2   0x00

ext void Filament15msCallback(void);

ext bool FilamentSetTarget(unsigned short target_current, unsigned short timeout_ms);
ext bool FilamentSelect(FILCODE_t selection, bool warmup);
ext bool FilamentSetDetection(void);
ext bool FilamentSyncSetMode(bool stat, unsigned short ma, unsigned short ms);
ext void FilamentOff(void);


// End Module Definition
#endif 
    