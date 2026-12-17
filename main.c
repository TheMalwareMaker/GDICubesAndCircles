#include <windows.h>
#include <mmsystem.h>
#include <math.h>

// Istruzioni di collegamento per Microsoft Visual Studio (MSVC)
#pragma comment(lib, "winmm.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "user32.lib")

#define BUFFER_SIZE 32768
#define SAMPLE_RATE 8000

HWAVEOUT hWaveOut;
WAVEHDR waveHeader[2];
short buffer[2][BUFFER_SIZE];
DWORD t = 0;
BOOL bRunning = TRUE;
DWORD globalStartTime = 0;

// Primo Bytebeat (per i primi 10 secondi)
BYTE bytebeat1(DWORD t) {
    return (BYTE)(t ^ t * (t >> 5 | t >> 4 | t >> 19));
}

// Secondo Bytebeat (attivo dopo 10 secondi)
BYTE bytebeat2(DWORD t) {
    return (BYTE)(((t >> 9 ^ (t >> 9) - 1 ^ 1) % 13) * t * (t >> 5 | t >> 4 | t >> 19));
}

// Selettore dinamico del Bytebeat basato sul tempo trascorso
BYTE getAudioSample(DWORD currentT) {
    // 8000 campioni al secondo * 10 secondi = 80000 campioni
    if (currentT < 80000) {
        return bytebeat1(currentT);
    } else {
        return bytebeat2(currentT);
    }
}

// Thread per la gestione della riproduzione audio in streaming continuo
DWORD WINAPI AudioThread(LPVOID lpParam) {
    WAVEFORMATEX wfx = { WAVE_FORMAT_PCM, 1, SAMPLE_RATE, SAMPLE_RATE, 1, 8, 0 };
    waveOutOpen(&hWaveOut, WAVE_MAPPER, &wfx, 0, 0, CALLBACK_NULL);

    // Inizializzazione del doppio buffer audio
    for (int i = 0; i < 2; i++) {
        ZeroMemory(&waveHeader[i], sizeof(WAVEHDR));
        waveHeader[i].lpData = (LPSTR)buffer[i];
        waveHeader[i].dwBufferLength = BUFFER_SIZE;
        for (int j = 0; j < BUFFER_SIZE; j++) buffer[i][j] = getAudioSample(t++);
        waveOutPrepareHeader(hWaveOut, &waveHeader[i], sizeof(WAVEHDR));
        waveOutWrite(hWaveOut, &waveHeader[i], sizeof(WAVEHDR));
    }

    int currentBuffer = 0;
    while (bRunning) {
        if (waveHeader[currentBuffer].dwFlags & WHDR_DONE) {
            for (int j = 0; j < BUFFER_SIZE; j++) buffer[currentBuffer][j] = getAudioSample(t++);
            waveOutWrite(hWaveOut, &waveHeader[currentBuffer], sizeof(WAVEHDR));
            currentBuffer = 1 - currentBuffer;
        }
        Sleep(10);
    }

    waveOutReset(hWaveOut);
    waveOutUnprepareHeader(hWaveOut, &waveHeader[0], sizeof(WAVEHDR));
    waveOutUnprepareHeader(hWaveOut, &waveHeader[1], sizeof(WAVEHDR));
    waveOutClose(hWaveOut);
    return 0;
}

// Struttura dati per le coordinate tridimensionali
typedef struct { float x, y, z; } Point3D;

// Calcola la rotazione tridimensionale di un punto sugli assi X e Y
Point3D Rotate(Point3D p, float angleX, float angleY) {
    Point3D out;
    float radX = angleX * 3.14159265f / 180.0f;
    float cosX = cosf(radX), sinX = sinf(radX);
    float y1 = p.y * cosX - p.z * sinX;
    float z1 = p.y * sinX + p.z * cosX;
    
    float radY = angleY * 3.14159265f / 180.0f;
    float cosY = cosf(radY), sinY = sinf(radY);
    out.x = p.x * cosY + z1 * sinY;
    out.y = y1;
    out.z = -p.x * sinY + z1 * cosY;
    return out;
}

int main() {
    // Nasconde la finestra console nativa
    ShowWindow(GetConsoleWindow(), SW_HIDE);
    
    globalStartTime = GetTickCount();
    
    // Avvia l'audio sincrono in background
    HANDLE hThread = CreateThread(NULL, 0, AudioThread, NULL, 0, NULL);

    // Definizione degli 8 vertici del cubo geometrico
    Point3D vertices[8] = {
        {-1, -1, -1}, {1, -1, -1}, {1, 1, -1}, {-1, 1, -1},
        {-1, -1,  1}, {1, -1,  1}, {1, 1,  1}, {-1, 1,  1}
    };
    
    // I 12 segmenti (spigoli) che uniscono i rispettivi vertici
    int edges[12][2] = {
        {0, 1}, {1, 2}, {2, 3}, {3, 0},
        {4, 5}, {5, 6}, {6, 7}, {7, 4},
        {0, 4}, {1, 5}, {2, 6}, {3, 7}
    };

    float angleX = 0.0f;
    float angleY = 0.0f;
    
    // Il ciclo grafico si disattiva da solo dopo 30 secondi (30000 ms)
    while (bRunning && (GetTickCount() - globalStartTime < 30000)) {
        HDC hdc = GetDC(NULL); // Cattura il Device Context dell'intero Desktop
        int w = GetSystemMetrics(SM_CXSCREEN);
        int h = GetSystemMetrics(SM_CYSCREEN);
        DWORD elapsed = GetTickCount() - globalStartTime;
        
        // Sceglie il modificatore visivo in base al tempo (10000 ms = 10 secondi)
        BYTE audioModifier = (elapsed < 10000) ? bytebeat1(t) : bytebeat2(t);
        
        // --- DISEGNO DEI CUBI ---
        HPEN hPen = CreatePen(PS_SOLID, 3, RGB(audioModifier, (t >> 3) & 255, (audioModifier * 2) & 255));
        HGDIOBJ hOldPen = SelectObject(hdc, hPen);

        int numCubes = 3;
        for (int c = 0; c < numCubes; c++) {
            int size = 80 + (audioModifier % 40) + c * 20;
            int centerX = (w / 2) + (int)(sinf(angleX * 0.02f + c) * (w / 4));
            int centerY = (h / 2) + (int)(cosf(angleY * 0.02f + c) * (h / 4));

            POINT projected[8];
            for (int i = 0; i < 8; i++) {
                Point3D r = Rotate(vertices[i], angleX + (c * 30), angleY + (c * 45));
                float distance = 2.5f;
                float zOffset = r.z + distance;
                
                projected[i].x = centerX + (int)((r.x / zOffset) * size);
                projected[i].y = centerY + (int)((r.y / zOffset) * size);
            }

            for (int i = 0; i < 12; i++) {
                MoveToEx(hdc, projected[edges[i][0]].x, projected[edges[i][0]].y, NULL);
                LineTo(hdc, projected[edges[i][1]].x, projected[edges[i][1]].y);
            }
        }
        
        SelectObject(hdc, hOldPen);
        DeleteObject(hPen);

        // --- DISEGNO DEI CERCHI COLORATI (Solo dopo 10 secondi) ---
        if (elapsed >= 10000) {
            // Usa un pennello trasparente per non coprire lo sfondo e una penna colorata spessa
            HBRUSH hOldBrush = SelectObject(hdc, GetStockObject(NULL_BRUSH));
            HPEN hCirclePen = CreatePen(PS_SOLID, 4, RGB((audioModifier * 3) & 255, audioModifier, ~(t >> 2) & 255));
            SelectObject(hdc, hCirclePen);
            
            // Genera cerchi concentrici o sparsi che pulsano a tempo di musica
            int numCircles = 4;
            int baseRadius = 50 + (audioModifier % 120);
            
            for (int i = 0; i < numCircles; i++) {
                int radius = baseRadius + (i * 35);
                // I cerchi compaiono in punti dinamici attorno al centro dello schermo
                int circleX = (w / 2) + (int)(cosf(angleX * 0.04f + i) * 100);
                int circleY = (h / 2) + (int)(sinf(angleY * 0.04f + i) * 100);
                
                Ellipse(hdc, circleX - radius, circleY - radius, circleX + radius, circleY + radius);
            }
            
            SelectObject(hdc, hOldPen);
            SelectObject(hdc, hOldBrush);
            DeleteObject(hCirclePen);
        }

        ReleaseDC(NULL, hdc);

        angleX += 2.0f;
        angleY += 3.0f;
        Sleep(15); 
    }

    // Interruzione pulita dei thread e chiusura dell'eseguibile
    bRunning = FALSE;
    WaitForSingleObject(hThread, 1000);
    CloseHandle(hThread);
    
    // Forza il rinfresco finale del desktop per cancellare i residui grafici
    InvalidateRect(NULL, NULL, TRUE);
    return 0;
}
