"""
Visualisation temps réel — Données capteurs via port série
==========================================================
Reçoit les trames JSON des microcontrôleurs (Arduino/STM32)
via UART et les affiche en graphique temps réel avec alertes.

Usage : python monitor_serie.py --port COM3 --baud 9600
Dépendances : pip install pyserial matplotlib
"""

import serial
import json
import time
import argparse
import threading
import collections
import matplotlib.pyplot as plt
import matplotlib.animation as animation
from datetime import datetime

# ── Paramètres par défaut ─────────────────────────────────────────────────────
PORT_DEFAUT  = "COM3"
BAUD_DEFAUT  = 9600
MAX_POINTS   = 60       # Fenêtre d'affichage (60 mesures)

# Seuils d'alerte
SEUIL_TEMP_MAX   = 35    # °C
SEUIL_TEMP_MIN   = 10    # °C
SEUIL_QUALITE    = 700   # valeur ADC (0–1023)
SEUIL_HUMIDITE   = 80    # %

# ── Buffers de données ────────────────────────────────────────────────────────
temps_buf    = collections.deque(maxlen=MAX_POINTS)
temp_buf     = collections.deque(maxlen=MAX_POINTS)
humid_buf    = collections.deque(maxlen=MAX_POINTS)
qualite_buf  = collections.deque(maxlen=MAX_POINTS)
alertes      = []

# ── Lecture série dans un thread dédié ───────────────────────────────────────
arret = threading.Event()

def lire_serie(port, baud):
    """Thread : lit les trames JSON du port série et remplit les buffers."""
    try:
        ser = serial.Serial(port, baud, timeout=2)
        print(f"[INFO] Connecté à {port} @ {baud} bauds")
    except serial.SerialException as e:
        print(f"[ERREUR] Impossible d'ouvrir {port} : {e}")
        print("[INFO] Mode démo — données simulées")
        simuler_donnees()
        return

    while not arret.is_set():
        try:
            ligne = ser.readline().decode('utf-8', errors='ignore').strip()
            if not ligne or ligne.startswith('['):
                continue

            data = json.loads(ligne)
            horodatage = datetime.now().strftime("%H:%M:%S")

            temps_buf.append(horodatage)
            temp_buf.append(data.get('temp', 0))
            humid_buf.append(data.get('humidite', 0))
            qualite_buf.append(data.get('qualite_air', 0))

            verifier_alertes(data, horodatage)

        except json.JSONDecodeError:
            pass
        except Exception as e:
            print(f"[ERREUR] {e}")

    ser.close()

def simuler_donnees():
    """Génère des données aléatoires pour tester sans matériel."""
    import random
    while not arret.is_set():
        horodatage = datetime.now().strftime("%H:%M:%S")
        data = {
            "temp":        random.uniform(18, 40),
            "humidite":    random.uniform(40, 90),
            "qualite_air": random.randint(300, 900),
        }
        temps_buf.append(horodatage)
        temp_buf.append(data['temp'])
        humid_buf.append(data['humidite'])
        qualite_buf.append(data['qualite_air'])
        verifier_alertes(data, horodatage)
        time.sleep(2)

def verifier_alertes(data, ts):
    """Détecte les dépassements de seuil et loggue les alertes."""
    msgs = []
    if data.get('temp', 0) > SEUIL_TEMP_MAX:
        msgs.append(f"TEMP HAUTE ({data['temp']:.1f}°C)")
    if data.get('temp', 0) < SEUIL_TEMP_MIN:
        msgs.append(f"TEMP BASSE ({data['temp']:.1f}°C)")
    if data.get('qualite_air', 0) > SEUIL_QUALITE:
        msgs.append(f"QUALITÉ AIR MAUVAISE ({data['qualite_air']})")
    if data.get('humidite', 0) > SEUIL_HUMIDITE:
        msgs.append(f"HUMIDITÉ ÉLEVÉE ({data['humidite']:.1f}%)")

    for msg in msgs:
        alerte = f"[{ts}] ⚠ {msg}"
        alertes.append(alerte)
        print(alerte)

# ── Interface graphique matplotlib ───────────────────────────────────────────
fig, (ax1, ax2, ax3) = plt.subplots(3, 1, figsize=(12, 8))
fig.suptitle("Monitoring Capteurs IoT — Temps Réel", fontsize=14, fontweight='bold')

def animer(frame):
    """Mise à jour des graphiques à chaque frame."""
    if len(temps_buf) < 2:
        return

    x = list(range(len(temps_buf)))
    labels = list(temps_buf)

    # Graphique température
    ax1.clear()
    ax1.plot(x, list(temp_buf), 'r-o', markersize=3, label='Température (°C)')
    ax1.axhline(SEUIL_TEMP_MAX, color='orange', linestyle='--', alpha=0.5, label=f'Seuil max {SEUIL_TEMP_MAX}°C')
    ax1.axhline(SEUIL_TEMP_MIN, color='blue',   linestyle='--', alpha=0.5, label=f'Seuil min {SEUIL_TEMP_MIN}°C')
    ax1.set_ylabel('°C')
    ax1.legend(loc='upper left', fontsize=8)
    ax1.grid(True, alpha=0.3)

    # Graphique humidité
    ax2.clear()
    ax2.plot(x, list(humid_buf), 'b-o', markersize=3, label='Humidité (%)')
    ax2.axhline(SEUIL_HUMIDITE, color='orange', linestyle='--', alpha=0.5, label=f'Seuil {SEUIL_HUMIDITE}%')
    ax2.set_ylabel('%')
    ax2.legend(loc='upper left', fontsize=8)
    ax2.grid(True, alpha=0.3)

    # Graphique qualité air
    ax3.clear()
    couleurs = ['red' if v > SEUIL_QUALITE else 'green' for v in qualite_buf]
    ax3.bar(x, list(qualite_buf), color=couleurs, alpha=0.7, label='Qualité air (ADC)')
    ax3.axhline(SEUIL_QUALITE, color='orange', linestyle='--', alpha=0.5, label=f'Seuil {SEUIL_QUALITE}')
    ax3.set_ylabel('ADC (0-1023)')
    ax3.legend(loc='upper left', fontsize=8)
    ax3.grid(True, alpha=0.3)

    # Étiquettes X : afficher seulement 6 labels
    if len(x) > 1:
        step = max(1, len(x) // 6)
        for ax in [ax1, ax2, ax3]:
            ax.set_xticks(x[::step])
            ax.set_xticklabels(labels[::step], rotation=30, fontsize=7)

    plt.tight_layout()

def main():
    parser = argparse.ArgumentParser(description='Monitoring capteurs temps réel')
    parser.add_argument('--port', default=PORT_DEFAUT)
    parser.add_argument('--baud', type=int, default=BAUD_DEFAUT)
    args = parser.parse_args()

    # Lancer le thread de lecture série
    t = threading.Thread(target=lire_serie, args=(args.port, args.baud), daemon=True)
    t.start()

    # Lancer l'animation matplotlib
    ani = animation.FuncAnimation(fig, animer, interval=2000, cache_frame_data=False)

    try:
        plt.show()
    except KeyboardInterrupt:
        pass
    finally:
        arret.set()
        print("\n[INFO] Monitoring arrêté.")

if __name__ == "__main__":
    main()
