#pragma once
// 5.1 virtuel : la musique stéréo est répartie sur six enceintes imaginaires (avant, centre, arrière, basses),
// puis ramenée aux deux oreilles avec le retard et le filtrage que chacune entendrait. Pensé pour un casque.
class Surround {
public:
    void set(int level);                   // 0 non, 1 léger, 2 moyen, 3 fort
    void run(float* lr, int frames);       // stéréo entrelacée à 48 kHz, valeurs de -1 à 1, modifiée sur place
private:
    enum { N = 4096 };                     // 85 ms de mémoire
    float l_[N] = {0}, r_[N] = {0}, m_[N] = {0}, sl_[N] = {0}, sr_[N] = {0};
    float low_[14] = {0};
    int at_ = 0, level_ = 0;
    float mix_ = 0;                        // fondu entre stéréo et 5.1, sans claquement
};
