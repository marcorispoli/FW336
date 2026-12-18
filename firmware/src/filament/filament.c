#define _FILAMENT_C

#include "application.h"
#include "filament.h"
#include "../adc/adc.h"
#include "Protocol/protocol.h"


static bool  FilamentVrefSetG1(unsigned short value );
static bool  FilamentVrefSetG2(unsigned short value );
static bool  FilamentCurrentSet(unsigned short ma );
static void  FilamentSetFocus(FILCODE_t selection);
static void  FilamentSetStatus(FILSTAT_t status);

static void FilamentDetectionSequence(void);

static void SyncSetOutput(bool stat);
static bool SyncGetInput(void);

// Impostazione dei fuoci:
// Il Fuoco A è selezionato con segnale spento
// Il Fuoco G è selezionato con segnale spento
#define SET_FILA uC_FOCUS_BA_Clear();
#define SET_FILB uC_FOCUS_BA_Set();
#define SET_FILG uC_FOCUS_PG_Clear();
#define SET_FILS uC_FOCUS_PG_Set();

#define SEQ_INIT    0
#define SEQ_WARMING 10
#define SEQ_CALIBRATION 20
#define SEQ_TARGET  30


bool FilamentSyncSetMode(bool stat, unsigned short ma, unsigned short ms){
    
   // Il modo sync può essere attivato solo con il fuoco in KEEPING
   if((stat) && (FIL_Data.status != FILSTAT_KEEPING)) return false;
   
   FIL_Data.sync.synch_mode = stat;
   FIL_Data.sync.target_current_ma = ma;
   FIL_Data.sync.target_tmo_ms = ms;
   
   // Aggiornamento CAN Status Register
   FilamentStatusRegister.synch_mode = stat;
   encodeStatusRegister(&FilamentStatusRegister);   
   return true;
}

void SyncSetOutput(bool stat){
   FIL_Data.sync.synch_out = stat;
   if(stat) uC_EXT_OUT1_Set(); 
   else uC_EXT_OUT1_Clear();     
}

bool SyncGetInput(void){
   FIL_Data.sync.synch_in = uC_EXT_IN1_Get();
   
   // Azzera il flagdi comando eseguito
   if(!FIL_Data.sync.synch_in) FIL_Data.sync.target_command_executed = false;
   return FIL_Data.sync.synch_in;
   
   
}

/**
 * This function set the externa dac 4821 to the 
 * requested value with Gain = 1.
 * 
 * The Maximum output voltage will be 2.048V
 * 
 * @param value = digital value [0:4095]
 * 
 * @return 
 */
bool  FilamentVrefSetG1(unsigned short value ){
    unsigned char buffer[2];
    bool result = false;
    
    buffer[0] = VREF_GAINx1|VREF_RUN;
    buffer[0] |= (unsigned char)  ((value & 0x0F00) >> 8);
    buffer[1] =  (unsigned char)  (value & 0x00FF);
 
    uC_CS_Clear();
    result = SERCOM4_SPI_Write((void*) buffer, 2);
    uC_CS_Set();  
    
    return result;
}

/**
 * This function set the externa dac 4821 to the 
 * requested value with Gain = 2.
 * 
 * The Maximum output voltage will be 4.096V
 * 
 * @param value = digital value [0:4095]
 * @return 
 */
bool  FilamentVrefSetG2(unsigned short value ){
    unsigned char buffer[2];
    bool result = false;
    
    buffer[0] = VREF_GAINx2|VREF_RUN;
    buffer[0] |= (unsigned char)  ((value & 0x0F00) >> 8);
    buffer[1] =  (unsigned char)  (value & 0x00FF);
 
    uC_CS_Clear();
    result = SERCOM4_SPI_Write((void*) buffer, 2);
    uC_CS_Set();  
    
    return result;
}


unsigned short FilamentCalibratedValue(unsigned short ma){
    
    float dac_ref = (float)FIL_Data.calibration.dac;
    float fil_ref = (float)FIL_Data.calibration.fil;
    FilamentCalibRegister.dacL = FIL_Data.calibration.dac;
    FilamentCalibRegister.dacH = FIL_Data.calibration.dac>>8;
    FilamentCalibRegister.filL = FIL_Data.calibration.fil;
    FilamentCalibRegister.filH = FIL_Data.calibration.fil>>8;
    encodeStatusRegister(&FilamentCalibRegister);
    
    FIL_Data.calibration.max_target_current = 4095 * (1.1111 * fil_ref / dac_ref);          // mA RMS!
    FIL_Data.calibration.current_resolution = 1.1111 * fil_ref * 1000/ dac_ref;             // uA RMS!
    
    FilamentResolutRegister.current_resolutionL = FIL_Data.calibration.current_resolution;
    FilamentResolutRegister.current_resolutionH = FIL_Data.calibration.current_resolution>>8;
    FilamentResolutRegister.max_target_currentL = FIL_Data.calibration.max_target_current;
    FilamentResolutRegister.max_target_currentH = FIL_Data.calibration.max_target_current>>8;
    encodeStatusRegister(&FilamentResolutRegister);
    
    unsigned short val = (unsigned short) ((float) ma * dac_ref / fil_ref );
    if(val > 4095) return 4095; 
    return val;
}

/**
 * Questa funzione imposta il valore RMS della corrente di filamento.
 * 
 * Il Valore RMS corrisponde al valore raddrizzato * 0.9
 * 
 * @param ma: è il valore rms richiesto
 * 
 * @return tru: l'impostazione è andata a buon fine
 */
bool FilamentCurrentSet(unsigned short ma){
        
    unsigned short N = FilamentCalibratedValue(ma);
    bool ris = FilamentVrefSetG1(N);
    if(ris){ 
        FIL_Data.calibration.selected_ref_dac = N;
        FIL_Data.calibration.selected_ref_current = ma;
    }
    
    return ris;    
}


void  FilamentSetStatus(FILSTAT_t status){
    FIL_Data.status = status;    
    FilamentStatusRegister.status = (unsigned char) status;
    encodeStatusRegister(&FilamentStatusRegister);
    return;
}

void FilamentOff(void){
    FilamentSetStatus(FILSTAT_OFF);
    FIL_Data.command = FILCMD_NONE;
    uC_REFDIS_Set();
    uC_FILON_Clear();
    FilamentCurrentSet(0);    
    SyncSetOutput(false);
    return;
}



void FilamentInit(void){
    
    // Azzeramento Vreference
    FilamentVrefSetG1(0);
    FilamentVrefSetG2(0);
    
    // Inizializzazione dati filamento
    for(int i=0; i<4; i++){
       FIL_Data.focus_data[i].status.detected = 0; 
    }
    
    // Seleziona il fuoco A grande e lo spegne
    FilamentOff();
    FilamentSetFocus(FILSEL_AL);
  
    // Spegne il synch out per la corrente target
    FilamentSyncSetMode(false,0,0);
    SyncSetOutput(false);
    SyncGetInput();
}

void  FilamentSetFocus(FILCODE_t selection){
    unsigned char findex = (unsigned char) selection;
    if(findex > 4) return;
    
    FIL_Data.focus_selected = selection; 

    // Seleziona la corretta combinazione di rele
    switch(selection){
        case FILSEL_AS:
            SET_FILA;
            SET_FILS;
            break;
        case FILSEL_AL:
            SET_FILA;
            SET_FILG;
            break;
        case FILSEL_BS:
            SET_FILB;
            SET_FILS;
            break;
        case FILSEL_BL:
            SET_FILB;
            SET_FILG;
            break;
    }
    
       
    FilamentStatusRegister.focus = findex;
    encodeStatusRegister(&FilamentStatusRegister);
    return;
}




/**
 * This function select a given focus and, if requested activates the warming current (KEEPING MODE)
 * 
 * @param focus
 * @param warmup
 * @return 
 */
bool FilamentSelect(FILCODE_t selection, bool warmup){    
    
    // Sicuramente toglie il synch out
    SyncSetOutput(false);
    
    // Se il filamento non è stato ancora identificato non fa nulla
    if(!FIL_Data.focus_data[selection].status.detected) return false;
    
    // Se il filamento da selezionare è in fault non fa nulla
    if(FilamentStatusRegister.fault) return false;
    
    // Se già è selezionato (o in corso di selezione) allora non fa nulla
    if((selection == FIL_Data.focus_selected) &&((FIL_Data.command == FILCMD_KEEPING)||(FIL_Data.status == FILSTAT_KEEPING))){        
        return true;
    }
    
    // Inizia la sequenza di attivazione del keeping.
    FIL_Data.command = FILCMD_KEEPING;
    FIL_Data.sequence.focus = selection;
    FIL_Data.sequence.delay = 0;
    if(warmup) FIL_Data.sequence.target_current = KEEPING_CURRENT;    
    else FIL_Data.sequence.target_current = 0;    
    
    FIL_Data.sequence.step = SEQ_INIT; 
    FilamentSetStatus(FILSTAT_PROCESSING);
    return true;
    
}


ext bool FilamentSetTarget(unsigned short target_current, unsigned short timeout_ms){
    
    // Non attiva un filamento non selezionato e non scaldato
    if( (FIL_Data.status != FILSTAT_KEEPING) && (FIL_Data.status != FILSTAT_TARGET)) return false;
    
    // Se il filamento da selezionare è in fault non fa nulla
    if(FilamentStatusRegister.fault) return false;
    
            
    // Inizia la sequenza di attivazione del running.
    FIL_Data.command = FILCMD_TARGET;
    FIL_Data.sequence.focus = FIL_Data.focus_selected;
    FIL_Data.sequence.delay = 0;
    FIL_Data.sequence.target_current = target_current;
    FIL_Data.sequence.timeout_ms = timeout_ms;
    
    FIL_Data.sequence.step = SEQ_WARMING;       
    FilamentSetStatus(FILSTAT_PROCESSING);
    SyncSetOutput(false);
    return true;
   
}

bool FilamentSetDetection(void){
    // Un altra operazione è in corso
    if((FIL_Data.command == FILCMD_TARGET) || (FIL_Data.command == FILCMD_KEEPING)) return false;
    
    // L'operazione è già partita
    if(FIL_Data.command == FILCMD_DETECTION) return true;
    
    // Inizia la sequenza di detection
    FIL_Data.command = FILCMD_DETECTION;   
    FIL_Data.sequence.delay = 0;
    
    FIL_Data.sequence.step = SEQ_INIT;      
    FIL_Data.sequence.focus = 0; // Primo codice filamento
    FIL_Data.sequence.target_current = KEEPING_CURRENT;
    FilamentSetStatus(FILSTAT_PROCESSING);
    SyncSetOutput(false);

    // Reset dello stato del filamento
    for(int i=0; i<4; i++){
        ((unsigned char*) &(FIL_Data.focus_data[i].status))[0] = 0;
    }
    
    // Inizializza con valori tipici (trimmer a meta corsa)  
    FIL_Data.calibration.dac=DAC_CALIB_REFERENCE;
    FIL_Data.calibration.fil=FIL_CALIB_REFERENCE;
    FIL_Data.calibration.max_target_current = 0;
    return true;
   
}


void FilamentDetectionSequence(void){
    static  bool calibrated = false;
    
    // Ritardo programmato dalla seqeunza in corso
    if(FIL_Data.sequence.delay){
        FIL_Data.sequence.delay--;
        return;
    }
    
    switch(FIL_Data.sequence.step){
        case SEQ_INIT:
            calibrated = false;
            FIL_Data.calibration.dac=DAC_CALIB_REFERENCE;
            FIL_Data.calibration.fil=FIL_CALIB_REFERENCE;
            FIL_Data.calibration.max_target_current = 0;

            FIL_Data.sequence.step++;
            break;
            
        case SEQ_INIT+1: // Spegne il filamento prima di aprire i relay per evitare archi
            FilamentCurrentSet(0);
            uC_REFDIS_Set();
            FIL_Data.sequence.delay = 14; // 200ms di spegnimento
            FIL_Data.sequence.step++;
            break;

        case (SEQ_INIT+2): // Attiva i rele e attende la commutazione prima di accendere la corrente
            FilamentSetFocus(FIL_Data.sequence.focus);                
            uC_FILON_Set();
            uC_REFDIS_Clear();
            FIL_Data.sequence.delay = 14; // 200ms di spegnimento
            FIL_Data.sequence.step++;
            break;

        case (SEQ_INIT+3): 
            // Attiva la rampa di corrente a partire da zero            
            FIL_Data.sequence.delay = 1; 
            FIL_Data.sequence.step = SEQ_WARMING;
            break;

        case SEQ_WARMING: // Inizio rampa perraggiungere il target di corrente richiesto            
            FIL_Data.sequence.delay = 0; 
            FIL_Data.sequence.step++;                
            break;

        case SEQ_WARMING+1:    
            FilamentCurrentSet(FIL_Data.calibration.selected_ref_current + CURRENT_RAMP);
            FIL_Data.sequence.delay = 0; 

            // Finisce qui sia che sia identificato o meno. Non si ammette un dac superiore 
            // per la corrente di KEEPING. Verificare il trimmer di regolazione se il filamento dovesse essere identificato
            if(FIL_Data.calibration.selected_ref_dac > MAX_DAC_REFERENCE){
                if(FIL_Data.focus_data[FIL_Data.sequence.focus].status.detected ){
                    FIL_Data.calibration.calibration_error = true;
                }                
                FIL_Data.sequence.step = SEQ_TARGET;
                break;
            }
            
            if(ADC_Data.ref_ifil > 300 )FIL_Data.focus_data[FIL_Data.sequence.focus].status.detected = 1; 
            else break;
 
            if( ADC_Data.ref_ifil < FIL_Data.sequence.target_current){                
                break;
            }
            
            // Corrente raggiunta
            if(!calibrated){
                FIL_Data.calibration.dac = FIL_Data.calibration.selected_ref_dac;
                FIL_Data.calibration.fil = ADC_Data.ref_ifil;
                calibrated = true;                    
            }

            FilamentCurrentSet(FIL_Data.sequence.target_current);
            FIL_Data.sequence.step = SEQ_TARGET;
            break;
            
            
        case SEQ_TARGET:                
            
            // Se c'è un errore di calibrazione si ferma qui
            if(FIL_Data.calibration.calibration_error){
                FIL_Data.command = FILCMD_NONE;                
                FilamentOff();
                return;               
            }
            
            // Selezione del prossimo fuoco            
            FIL_Data.sequence.focus++;
            if((unsigned char) FIL_Data.sequence.focus > 3){
                FIL_Data.command = FILCMD_NONE;                
                FilamentOff();
                return;
            }
            
            // Procede con il fuoco successivo
            FIL_Data.sequence.delay = 0;
            FIL_Data.sequence.step = SEQ_INIT+1;     
            break;   
    }
    
    return ;
}

void FilamentActivationSequence(void){
    
    // Ritardo programmato dalla seqeunza in corso
    if(FIL_Data.sequence.delay){
        FIL_Data.sequence.delay--;
        return;
    }

    
    switch(FIL_Data.sequence.step){
        case SEQ_INIT: // Spegne il filamento prima di aprire i relay per evitare archi
            FilamentCurrentSet(0);
            uC_REFDIS_Set();
            FIL_Data.sequence.delay = 14; // 200ms di spegnimento
            FIL_Data.sequence.step++;
            break;

        case (SEQ_INIT+1): // Attiva i rele e attende la commutazione prima di accendere la corrente
            FilamentSetFocus(FIL_Data.sequence.focus);                
            uC_FILON_Set();
            uC_REFDIS_Clear();
            FIL_Data.sequence.delay = 14; // 200ms di spegnimento
            FIL_Data.sequence.step++;
            break;

        case (SEQ_INIT+2): 
            
            // Finisce qui se si voleva solo selezionare il filamento
            if(FIL_Data.sequence.target_current == 0){
                FIL_Data.command = FILCMD_NONE;
                FilamentSetStatus(FILSTAT_OFF);
                FIL_Data.sequence.delay = 0;
                return;
            }
            
            // Attiva la rampa di corrente a partire da zero            
            FIL_Data.sequence.delay = 1; 
            FIL_Data.sequence.step = SEQ_WARMING;
            break;

        case SEQ_WARMING: // Inizio rampa perraggiungere il target di corrente richiesto            
            FIL_Data.sequence.delay = 0; 
            FIL_Data.sequence.step++;                
            break;

        case SEQ_WARMING+1:                

            // Al raggiungimento della corrente di target si va alla sezione di chiusura
            if(ADC_Data.ref_ifil >= FIL_Data.sequence.target_current){
                FilamentCurrentSet(FIL_Data.sequence.target_current);
                FIL_Data.sequence.step = SEQ_TARGET;
                FIL_Data.sequence.delay = 0; 
                break;
            }

            // Incrementa il valore della corrente
            FilamentCurrentSet(FIL_Data.calibration.selected_ref_current + CURRENT_RAMP);
            FIL_Data.sequence.delay = 0; 
            
            // Finisce qui sia che sia identificato o meno. Non si ammette un dac superiore 
            // per la corrente di KEEPING. Verificare il trimmer di regolazione se il filamento dovesse essere identificato
            if(FIL_Data.calibration.selected_ref_dac >= 4095){
                FIL_Data.calibration.calibration_error = true;                
                FIL_Data.sequence.step = SEQ_TARGET;
                break;
            }
            break;

        case SEQ_TARGET:    
            FIL_Data.command = FILCMD_NONE;
            FIL_Data.sequence.delay = 0;
            
            if(FIL_Data.calibration.calibration_error){
                FilamentOff();
                break;
            }
            
            // Se il comando era il mantenimento allora finisce qui
            if(FIL_Data.command == FILCMD_KEEPING){
                FilamentSetStatus(FILSTAT_KEEPING);
            }else{
                FilamentSetStatus(FILSTAT_TARGET);
                SyncSetOutput(true);
            }
            break;
    }

    return;
}

void Filament15msCallback(void){
    
    FilamentDgnRegister.filas = ((unsigned char*) &FIL_Data.focus_data[(unsigned char) FILSEL_AS].status)[0];
    FilamentDgnRegister.filal = ((unsigned char*) &FIL_Data.focus_data[(unsigned char) FILSEL_AL].status)[0];
    FilamentDgnRegister.filbs = ((unsigned char*) &FIL_Data.focus_data[(unsigned char) FILSEL_BS].status)[0];
    FilamentDgnRegister.filbl = ((unsigned char*) &FIL_Data.focus_data[(unsigned char) FILSEL_BL].status)[0];
    encodeStatusRegister(&FilamentDgnRegister);
    
    // Verifica delle condizioni di fault per il filamento selezionato    
    if(FIL_Data.focus_data[FIL_Data.focus_selected].status.detected){
        if(FIL_Data.focus_data[FIL_Data.focus_selected].status.filament_open) FilamentStatusRegister.fault = 1;    
        else if(FIL_Data.focus_data[FIL_Data.focus_selected].status.high_current) FilamentStatusRegister.fault = 1;    
        //else if(FIL_Data.focus_data[FIL_Data.focus_selected].status.low_current) FilamentStatusRegister.fault = 1;    
        else if(FIL_Data.focus_data[FIL_Data.focus_selected].status.max_current) FilamentStatusRegister.fault = 1;    
        //else if(FIL_Data.focus_data[FIL_Data.focus_selected].status.calibration) FilamentStatusRegister.fault = 1;    
        else FilamentStatusRegister.fault = 0;        
    }else FilamentStatusRegister.fault = 0;        

    // Aggiorna il registro del can bus con i dati aggiornati)
    encodeStatusRegister(&FilamentStatusRegister);
    encodeStatusRegister(&FilamentMonitorRegister);
    
    // Led di Fault in caso di filamento con anomalie presenti
    if(FilamentStatusRegister.fault){
        LED_FLT_Set();
    }else LED_FLT_Clear();
    
    // Controlli in stato di KEEPING e RUNNING per i filamenti identificati
    if((FIL_Data.status == FILSTAT_TARGET) || (FIL_Data.status == FILSTAT_KEEPING)){

        // Diagnostica sulla corrente massima sempre
        if(ADC_Data.rms_ifil > ABSOLUTE_RMS_CURRENT){
            FilamentOff();
            SyncSetOutput(false);
            FIL_Data.focus_data[FIL_Data.focus_selected].status.max_current = 1;
            return;
        }
                
        // Calcola l'impedenza ma solo in KEEPING
        if((FIL_Data.status == FILSTAT_KEEPING)){            
            
            // Limite superiore di corrente oltre il quale è meglio fermare il filamento            
            if(ADC_Data.ref_ifil > KEEPING_CURRENT_HIGH ){ 
                FIL_Data.focus_data[FIL_Data.focus_selected].status.high_current = 1;
                FilamentOff();
                return;
            }
            
            // Verifica dell'impedenza
            float Z = ADC_Data.rms_vfil / ADC_Data.rms_ifil;
            if(Z > 3) {
                FIL_Data.focus_data[FIL_Data.focus_selected].status.filament_open = 1;
            }
            
            // Aggiornamento automatico della calibrazione            
            if((ADC_Data.ref_ifil > KEEPING_CURRENT_AUTO_HIGH) ||(ADC_Data.ref_ifil < KEEPING_CURRENT_AUTO_LOW)){
                FIL_Data.focus_data[FIL_Data.focus_selected].status.low_current = 1;
                FIL_Data.calibration.dac = FIL_Data.calibration.selected_ref_dac;
                FIL_Data.calibration.fil = ADC_Data.ref_ifil;
                FilamentCurrentSet(FIL_Data.calibration.selected_ref_current);                
                                    
            }else{
                FIL_Data.focus_data[FIL_Data.focus_selected].status.low_current = 0;
            }
        
        }
       
        // Verifica se il timer del target è finito: riporta a Keeping il filamento
        if(FIL_Data.status == FILSTAT_TARGET){
              if(FIL_Data.sequence.timeout_ms <= (unsigned short) 15) {
                FilamentCurrentSet(KEEPING_CURRENT);
                FilamentSetStatus(FILSTAT_KEEPING);                   
                SyncSetOutput(false);
                return;                    
            }
            FIL_Data.sequence.timeout_ms = FIL_Data.sequence.timeout_ms - 15;
        }else{
            // In KEEPING, verifica se deve attivare il Target con il synch mode
            // Il comando può essere eseguito una sola volta per transione SYNC Input OFF->ON
            if(SyncGetInput()){
                if(!FIL_Data.sync.target_command_executed){                    
                    FIL_Data.sync.target_command_executed = FilamentSetTarget(FIL_Data.sync.target_current_ma, FIL_Data.sync.target_tmo_ms);
                }                
            }
            
        }

    }
    
    
     
    // Sequenza di attivazione
    if(FIL_Data.command != FILCMD_NONE) {
        if(FIL_Data.command == FILCMD_DETECTION) FilamentDetectionSequence();
        else FilamentActivationSequence();
    }
    
    
  
            
    return;
    
}
