## Sample Output

### Process Summary

```text
$ ./procindex summary

ProcIndex Snapshot

Processes indexed: 247
Root-owned: 138
Sleeping: 193
Running: 4
Total Threads: 612
Total resident memory: 2846720 KiB
High-RSS flagged: 12
Many-thread flagged: 18
```

### Process Lookup

```text
$ ./procindex find 1842

PID: 1842
PPID: 1024
Name: gnome-shell
State: S
User ID: 1000
Threads: 12
VmRSS: 284560 KiB
Flags:
High VmRSS.
High Number of Threads.
```

### Top Processes by Memory Usage

```text
$ ./procindex top 5

1. PID 2314    firefox         482304 KiB
2. PID 1842    gnome-shell     284560 KiB
3. PID 2910    code            192512 KiB
4. PID 1628    Xorg            114688 KiB
5. PID 3102    python3         81920 KiB
```

### Child Processes

```text
$ ./procindex children 1024

Children of Process 1024:
1. PID: 1842    gnome-shell
2. PID: 1905    gsd-power
3. PID: 1912    gsd-media-keys
Total child processes: 3
```

Output varies depending on the system and its running processes.