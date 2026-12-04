import subprocess

CHOICES = {"1": "easy", "2": "medium", "3": "hard"}

choice = ""
while choice not in CHOICES:
    choice = input("Choose 1=easy, 2=medium, 3=hard: ").strip()

subprocess.run(["pio", "run", "-e", CHOICES[choice], "-t", "upload"], check=True)