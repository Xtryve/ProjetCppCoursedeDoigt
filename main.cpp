#include "mbed.h"
#include <chrono>

using namespace std::chrono;

// ==========================================
// CLASSE : TRACKBALL GROVE
// ==========================================
class GroveTrackball {
private:
    I2C& i2c;
    static const int I2C_ADDR = 0x4A << 1;

    uint8_t readReg(uint8_t reg) {
        char cmd[3] = {0x00, (char)reg, 0x01};
        i2c.write(I2C_ADDR, cmd, 3);
        char data[1] = {0};
        i2c.read(I2C_ADDR, data, 1);
        return data[0];
    }

public:
    GroveTrackball(I2C& i2c_bus) : i2c(i2c_bus) {}

    // Retourne la somme de tous les mouvements depuis le dernier appel
    int getNewMoves() {
        int moves = 0;
        moves += readReg(0x00); // UP
        moves += readReg(0x01); // DOWN
        moves += readReg(0x02); // LEFT
        moves += readReg(0x03); // RIGHT
        moves += readReg(0x04); // CLICK
        return moves;
    }
};

// ==========================================
// CLASSE : AFFICHEUR SEEED QUAD
// ==========================================
class QuadDisplay {
private:
    I2C& i2c;
    static const int I2C_ADDR = 0x71 << 1;
    uint8_t buffer[17];

    // Dictionnaire des caractères utiles
    const uint16_t FONT_NUM[10] = {0x4478, 0x0060, 0x0758, 0x0770, 0x4360, 0x4730, 0x4738, 0x0070, 0x4778, 0x4770};
    const uint16_t CHAR_P = 0x4358;
    const uint16_t CHAR_E = 0x4718;
    const uint16_t CHAR_G = 0x4538;
    const uint16_t CHAR_A = 0x4378;
    const uint16_t CHAR_L = 0x4408;

    void setDigitRaw(int tube_num, uint16_t value) {
        if (tube_num < 1 || tube_num > 4) return;
        
        int low_idx = 1 + (tube_num * 2);
        int high_idx = low_idx + 1;
        buffer[low_idx] = value & 0xFF;
        buffer[high_idx] = value >> 8;

        bool bit1 = (value & 0x02) != 0;
        bool bit2 = (value & 0x04) != 0;

        switch (tube_num) {
            case 1:
                buffer[11] = (buffer[11] & ~0x18) | (bit1 << 4) | (bit2 << 3); break;
            case 2:
                buffer[11] = (buffer[11] & ~0x40) | (bit1 << 6);
                buffer[12] = (buffer[12] & ~0x40) | (bit2 << 6); break;
            case 3:
                buffer[11] = (buffer[11] & ~0x20) | (bit1 << 5);
                buffer[12] = (buffer[12] & ~0x02) | (bit2 << 1); break;
            case 4:
                buffer[12] = (buffer[12] & ~0x05) | (bit1 << 2) | (bit2 << 0); break;
        }
    }

public:
    QuadDisplay(I2C& i2c_bus) : i2c(i2c_bus) {}

    void init() {
        char cmd[1];
        cmd[0] = 0x21; i2c.write(I2C_ADDR, cmd, 1);
        cmd[0] = 0x81; i2c.write(I2C_ADDR, cmd, 1);
        cmd[0] = 0xEF; i2c.write(I2C_ADDR, cmd, 1);
        clear();
    }

    void clear() {
        for(int i = 0; i < 17; i++) buffer[i] = 0;
    }

    void refresh() {
        buffer[0] = 0x00;
        i2c.write(I2C_ADDR, (char*)buffer, 17);
    }

    void showNumber(int num) {
        clear();
        if(num > 9999) num = 9999;
        if (num >= 1000) setDigitRaw(1, FONT_NUM[(num / 1000) % 10]);
        if (num >= 100)  setDigitRaw(2, FONT_NUM[(num / 100) % 10]);
        if (num >= 10)   setDigitRaw(3, FONT_NUM[(num / 10) % 10]);
        setDigitRaw(4, FONT_NUM[num % 10]);
        refresh();
    }

    void showPlayerWait(int player) {
        clear();
        setDigitRaw(2, CHAR_P);             // Affiche 'P'
        setDigitRaw(3, FONT_NUM[player]);   // Affiche '1' ou '2'
        refresh();
    }

    void showWinner(int player) {
        showPlayerWait(player); // Même affichage (ex: " P1 ")
    }

    void showTie() {
        clear();
        setDigitRaw(1, CHAR_E); // E
        setDigitRaw(2, CHAR_G); // G
        setDigitRaw(3, CHAR_A); // A
        setDigitRaw(4, CHAR_L); // L
        refresh();
    }
};

// ==========================================
// CLASSE : CONTROLEUR DU JEU
// ==========================================
class FingerRaceGame {
private:
    GroveTrackball& trackball;
    QuadDisplay& display;
    DigitalIn& button;
    Timer timer;

    enum GameState { WAIT_P1, PLAY_P1, WAIT_P2, PLAY_P2, SHOW_WINNER };
    GameState state;

    int scoreP1;
    int scoreP2;

    bool isButtonPressed() {
        return button.read() == 1;
    }

public:
    FingerRaceGame(GroveTrackball& tb, QuadDisplay& disp, DigitalIn& btn) 
        : trackball(tb), display(disp), button(btn), state(WAIT_P1) {}

    void run() {
        display.init();
        printf("\n--- COURSE DE DOIGT : PREPAREZ-VOUS ! ---\n");

        while (true) {
            switch (state) {
                
                // --- JOUEUR 1 ATTENTE ---
                case WAIT_P1:
                    display.showPlayerWait(1);
                    if (isButtonPressed()) {
                        scoreP1 = 0;
                        trackball.getNewMoves();
                        timer.reset();
                        timer.start();
                        display.showNumber(scoreP1);
                        printf("JOUEUR 1 : C'est parti pour 15 secondes !\n");
                        state = PLAY_P1;
                        ThisThread::sleep_for(300ms); // Anti-rebond du bouton
                    }
                    break;

                // --- JOUEUR 1 EN JEU ---
                case PLAY_P1:
                    scoreP1 += trackball.getNewMoves();
                    display.showNumber(scoreP1);

                    // Vérifie si 15 secondes se sont écoulées
                    if (timer.elapsed_time() >= 15s) {
                        timer.stop();
                        printf("FIN JOUEUR 1 ! Score : %d\n", scoreP1);
                        state = WAIT_P2;
                        ThisThread::sleep_for(1000ms); // Petite pause pour ne pas skip accidentellement
                    }
                    break;

                // --- JOUEUR 2 ATTENTE ---
                case WAIT_P2:
                    display.showPlayerWait(2);
                    if (isButtonPressed()) {
                        scoreP2 = 0;
                        trackball.getNewMoves(); // Vide le capteur
                        timer.reset();
                        timer.start();
                        display.showNumber(scoreP2);
                        printf("JOUEUR 2 : C'est parti pour 15 secondes !\n");
                        state = PLAY_P2;
                        ThisThread::sleep_for(300ms);
                    }
                    break;

                // --- JOUEUR 2 EN JEU ---
                case PLAY_P2:
                    scoreP2 += trackball.getNewMoves();
                    display.showNumber(scoreP2);

                    if (timer.elapsed_time() >= 15s) {
                        timer.stop();
                        printf("FIN JOUEUR 2 ! Score : %d\n", scoreP2);
                        state = SHOW_WINNER;
                    }
                    break;

                // --- RESULTAT FINAL ---
                case SHOW_WINNER:
                    if (scoreP1 > scoreP2) {
                        display.showWinner(1);
                    } else if (scoreP2 > scoreP1) {
                        display.showWinner(2);
                    } else {
                        display.showTie(); // Affiche "EGAL"
                    }

                    // Appuyer sur le bouton relance une nouvelle partie
                    if (isButtonPressed()) {
                        printf("\n--- NOUVELLE PARTIE ---\n");
                        state = WAIT_P1;
                        ThisThread::sleep_for(300ms);
                    }
                    break;
            }

            // Boucle très rapide pour que l'affichage soit fluide
            ThisThread::sleep_for(20ms);
        }
    }
};

// ==========================================
// FONCTION MAIN
// ==========================================
I2C global_i2c(I2C_SDA, I2C_SCL); 
DigitalIn global_btn(p21);

int main() {
    // Fréquence I2C
    global_i2c.frequency(100000);

    // Initialisation des objets matériels
    GroveTrackball trackball(global_i2c);
    QuadDisplay display(global_i2c);

    // Création et lancement du jeu
    FingerRaceGame game(trackball, display, global_btn);
    game.run();
}