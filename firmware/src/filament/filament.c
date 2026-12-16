#define _FILAMENT_C

#include "application.h"
#include "filament.h"
#include "../adc/adc.h"
#include "Protocol/protocol.h"


static bool  FilamentVrefSetG1(unsigned short value );
static bool  FilamentVrefSetG2(unsigned short value );
static bool  FilamentRMSCurrentSet(unsigned short ma );
static void  FilamentSetFocus(FILSEL_t focus);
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
#define SEQ_TARGET  20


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
    float val = (unsigned short) ((float) ma * (float) DAC_REFERENCE/ (float) ImA_REFERENCE );
    if(val > 4095) return 4095; 
    return (unsigned short) val;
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
bool FilamentRMSCurrentSet(unsigned short ma){
    
    // Limita il valore massimo selezionabile 
    if(ma > MAX_SELECTABLE_CURRENT_mA) ma = MAX_SELECTABLE_CURRENT_mA;    
        
    unsigned short N = FilamentCalibratedValue(ma);
    bool ris = FilamentVrefSetG1(N);
    if(ris) FIL_Data.rms_current = ma;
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
    FilamentRMSCurrentSet(0);    
    SyncSetOutput(false);
    return;
}



void FilamentInit(void){
    
    // Azzeramento Vreference
    FilamentVrefSetG1(0);
    FilamentVrefSetG2(0);
    
    // Seleziona il fuoco A grande e lo spegne
    FilamentOff();
    FilamentSetFocus(FILSEL_AL);
  
    // Spegne il synch out per la corrente target
    FilamentSyncSetMode(false,0,0);
    SyncSetOutput(false);
    SyncGetInput();
}



void  FilamentSetFocus(FILSEL_t focus){

    // Seleziona la corretta combinazione di rele
    switch(focus){
        case FILSEL_AS:
            SET_FILA;
            SET_FILS;
            FIL_Data.focus.fildgn_ptr = &FIL_Data.focus.filas;
            break;
        case FILSEL_AL:
            SET_FILA;
            SET_FILG;
            FIL_Data.focus.fildgn_ptr = &FIL_Data.focus.filal;
            break;
        case FILSEL_BS:
            SET_FILB;
            SET_FILS;
            FIL_Data.focus.fildgn_ptr = &FIL_Data.focus.filbs;
            break;
        case FILSEL_BL:
            SET_FILB;
            SET_FILG;
            FIL_Data.focus.fildgn_ptr = &FIL_Data.focus.filbl;
            break;
        default:
            focus = FILSEL_AL;
            SET_FILA;
            SET_FILG;
            FIL_Data.focus.fildgn_ptr = &FIL_Data.focus.filal;
            break;
    }
    
    FIL_Data.focus.code = focus;    
     
    FilamentStatusRegister.focus = (unsigned char) FIL_Data.focus.code;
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
bool FilamentSelect(FILSEL_t focus, bool warmup){    
    
    // Sicuramente toglie il synch out
    SyncSetOutput(false);
            
    // Se già è selezionato (o in corso di selezione) allora non fa nulla
    if((focus == FIL_Data.focus.code) &&((FIL_Data.command == FILCMD_KEEPING)||(FIL_Data.status == FILSTAT_KEEPING))){
        if(FIL_Data.rms_current != KEEPING_CURRENT)   FilamentRMSCurrentSet((unsigned short) KEEPING_CURRENT);
        return true;
    }
    
    // Inizia la sequenza di attivazione del keeping.
    FIL_Data.command = FILCMD_KEEPING;
    FIL_Data.sequence.focus = focus;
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
    
    // Se già la corrente era in target, ne aggiorna solo il valore o il tmo
    if(FIL_Data.command == FILCMD_TARGET){
        FIL_Data.sequence.target_current = target_current;
        FIL_Data.sequence.timeout_ms = timeout_ms;
        
        // Aggiorna immediatamente il livello di corrente
        if(FIL_Data.rms_current > target_current){
            FilamentRMSCurrentSet(target_current);
        }else{
            SyncSetOutput(false);
            FIL_Data.sequence.step = SEQ_WARMING;     
            FilamentSetStatus(FILSTAT_PROCESSING);
        }
        
        return true;
    }
    
    // Inizia la sequenza di attivazione del running.
    FIL_Data.command = FILCMD_TARGET;
    FIL_Data.sequence.focus = FIL_Data.focus.code;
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
    FIL_Data.sequence.target_current = DETECTION_CURRENT;
    FilamentSetStatus(FILSTAT_PROCESSING);
    SyncSetOutput(false);

    // Reset di tutti i fault e dell'identificativo
    ((unsigned char*) &FIL_Data.focus.filas)[0] = 0;
    ((unsigned char*) &FIL_Data.focus.filal)[0] = 0;
    ((unsigned char*) &FIL_Data.focus.filbs)[0] = 0;
    ((unsigned char*) &FIL_Data.focus.filbl)[0] = 0;

    return true;
   
}


void FilamentDetectionSequence(void){
    
    // Ritardo programmato dalla seqeunza in corso
    if(FIL_Data.sequence.delay){
        FIL_Data.sequence.delay--;
        return;
    }
    switch(FIL_Data.sequence.step){
        
        case SEQ_INIT: // Spegne il filamento prima di aprire i relay per evitare archi
            FilamentRMSCurrentSet(0);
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
            if(FIL_Data.rms_current >= FIL_Data.sequence.target_current){                
                FIL_Data.sequence.step = SEQ_TARGET;
                FIL_Data.sequence.delay = 0; 
                break;
            }

            // Incrementa il valore della corrente
            FilamentRMSCurrentSet(FIL_Data.rms_current + CURRENT_RAMP);
            FIL_Data.sequence.delay = 0; 
            break;

        case SEQ_TARGET:                
            // Fine sequenza
            if(ADC_Data.rms_ifil > 300 ) FIL_Data.focus.fildgn_ptr->detected = 1;
            FIL_Data.sequence.focus++;
            
            // Fine sequenza fuochi. COmando finisce qui
            if(FIL_Data.sequence.focus == FILSEL_COUNT){
                FIL_Data.command = FILCMD_NONE;                
                FilamentOff();
                return;
            }
            
            // Procede con il fuoco successivo
            FIL_Data.sequence.delay = 0;
            FIL_Data.sequence.step = SEQ_INIT;     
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
            FilamentRMSCurrentSet(0);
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
            if(FIL_Data.rms_current >= FIL_Data.sequence.target_current){
                FilamentRMSCurrentSet(FIL_Data.sequence.target_current);
                FIL_Data.sequence.step = SEQ_TARGET;
                FIL_Data.sequence.delay = 0; 
                break;
            }

            // Incrementa il valore della corrente
            FilamentRMSCurrentSet(FIL_Data.rms_current + CURRENT_RAMP);
            FIL_Data.sequence.delay = 0; 
            break;

        case SEQ_TARGET:    
            
            // Fine sequenza
            if(ADC_Data.rms_ifil > 300 ) FIL_Data.focus.fildgn_ptr->detected = 1;
            FIL_Data.command = FILCMD_NONE;
            FIL_Data.sequence.delay = 0;
            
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
    
   
    FilamentDgnRegister.filas = ((unsigned char*) &FIL_Data.focus.filas)[0];
    FilamentDgnRegister.filal = ((unsigned char*) &FIL_Data.focus.filal)[0];
    FilamentDgnRegister.filbs = ((unsigned char*) &FIL_Data.focus.filbs)[0];
    FilamentDgnRegister.filbl = ((unsigned char*) &FIL_Data.focus.filbl)[0];
    encodeStatusRegister(&FilamentDgnRegister);
    
    if((FIL_Data.focus.filas.fault) || (FIL_Data.focus.filal.fault) ||(FIL_Data.focus.filbs.fault) || (FIL_Data.focus.filbl.fault))
    {
        FilamentStatusRegister.fault = 1;        
    }else FilamentStatusRegister.fault = 0;        

    // Aggiorna il registro del can bus con i dati aggiornati)
    encodeStatusRegister(&FilamentStatusRegister);
    encodeStatusRegister(&FilamentMonitorRegister);
    
    // Led di Fault in caso di filamento con anomalie presenti
    if(FIL_Data.focus.fildgn_ptr->fault){
        LED_FLT_Set();
    }else LED_FLT_Clear();
    
    // Controlli in stato di KEEPING e RUNNING per i filamenti identificati
    if((FIL_Data.status == FILSTAT_TARGET) || (FIL_Data.status == FILSTAT_KEEPING)){

        
        // Diagnostica sulla corrente massima sempre
        if(ADC_Data.rms_ifil > ABSOLUTE_RMS_CURRENT){
            FilamentOff();
            SyncSetOutput(false);
            FIL_Data.focus.fildgn_ptr->max_current = 1;
            FIL_Data.focus.fildgn_ptr->fault = 1;
            return;
        }else if(FIL_Data.focus.fildgn_ptr->detected) {
            // Se il filamento risulta aperto deve essere spento
            if(ADC_Data.rms_ifil < 200 ){
                SyncSetOutput(false);
                FilamentOff();
                FIL_Data.focus.fildgn_ptr->filament_open = 1;
                FIL_Data.focus.fildgn_ptr->fault = 1;
                return;
            }else if(ADC_Data.rms_ifil < FIL_Data.rms_current * 0.85 ) {
                FIL_Data.focus.fildgn_ptr->low_current = 1;
                FIL_Data.focus.fildgn_ptr->fault = 1;
                return;
            }else if(ADC_Data.rms_ifil > FIL_Data.rms_current * 1.15 ){ 
                FIL_Data.focus.fildgn_ptr->high_current = 1;
                FIL_Data.focus.fildgn_ptr->fault = 1;
                return;
            }           
            
            // Calcola l'impedenza ma solo in KEEPING
            if((FIL_Data.status == FILSTAT_KEEPING)){
                float Z = ADC_Data.rms_vfil / ADC_Data.rms_ifil;
                if(Z > 3) {
                    FIL_Data.focus.fildgn_ptr->filament_open = 1;
                    FIL_Data.focus.fildgn_ptr->fault = 1;
                    return;
                }
            }
        }
        
        
        // Verifica se il timer del target è finito: riporta a Keeping il filamento
        if(FIL_Data.status == FILSTAT_TARGET){
              if(FIL_Data.sequence.timeout_ms <= (unsigned short) 15) {
                FilamentRMSCurrentSet(KEEPING_CURRENT);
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
