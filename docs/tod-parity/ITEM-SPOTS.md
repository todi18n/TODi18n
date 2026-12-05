# Pickup spots per Arcade chapter (s67, 2026-11-16)

Port run of `--arcade N` with `HOTD2_WARP=16 HOTD2_AUTOTYPE=1 HOTD2_PICKUPLOG=1`. Lines are `section kind item fn`; `item` is the value after the roll (a random spot shows different items between runs), kinds 4 = barrel, 40 = civilian, 50/12/1/31/34 etc. are komono / enemy records whose first parameter is not always a pickup. Only the type-0x41 records with item != 0 are listed, one line per distinct value.


## Chapter 1

```
section=10 kind=4 item=3 fn=465FB0
section=10 kind=50 item=5 fn=467E50
section=2 kind=40 item=10 fn=46C570
section=5 kind=4 item=5 fn=465FB0
section=5 kind=4 item=8 fn=465FB0
section=7 kind=4 item=6 fn=465FB0
section=8 kind=31 item=1 fn=46A1C0
section=8 kind=34 item=14 fn=46A580
section=8 kind=34 item=8 fn=46A580
section=8 kind=40 item=1 fn=46C570
section=8 kind=50 item=3 fn=467E50
```

## Chapter 2

```
section=10 kind=12 item=2 fn=467E50
section=10 kind=4 item=10 fn=465FB0
section=10 kind=4 item=3 fn=465FB0
section=10 kind=4 item=4 fn=465FB0
section=10 kind=4 item=8 fn=465FB0
section=12 kind=40 item=6 fn=46C570
section=12 kind=50 item=4 fn=467E50
section=12 kind=58 item=4 fn=46F580
section=14 kind=12 item=3 fn=467E50
section=14 kind=40 item=7 fn=46C570
section=14 kind=50 item=1 fn=467E50
section=15 kind=40 item=8 fn=46C570
section=15 kind=4 item=2 fn=465FB0
section=15 kind=4 item=3 fn=465FB0
section=15 kind=4 item=4 fn=465FB0
section=16 kind=40 item=4 fn=46C570
section=16 kind=4 item=3 fn=465FB0
section=16 kind=4 item=8 fn=465FB0
section=17 kind=1 item=3 fn=46E3A0
section=17 kind=1 item=9 fn=46E3A0
section=2 kind=40 item=17 fn=46C570
section=2 kind=40 item=1 fn=46C570
section=2 kind=4 item=3 fn=465FB0
section=2 kind=4 item=4 fn=465FB0
section=2 kind=66 item=1 fn=46FE00
section=4 kind=37 item=1 fn=46B5F0
section=4 kind=37 item=3 fn=46B5F0
section=4 kind=4 item=5 fn=465FB0
section=4 kind=4 item=8 fn=465FB0
section=53 kind=40 item=2 fn=46C570
section=55 kind=1 item=1 fn=46E3A0
section=55 kind=40 item=15 fn=46C570
section=6 kind=4 item=3 fn=465FB0
section=8 kind=14 item=2 fn=468180
```

## Chapter 3

```
section=13 kind=1 item=5 fn=46E3A0
section=14 kind=4 item=10 fn=465FB0
section=14 kind=4 item=3 fn=465FB0
section=14 kind=4 item=7 fn=465FB0
section=14 kind=4 item=8 fn=465FB0
section=15 kind=31 item=4 fn=46A1C0
section=15 kind=43 item=1 fn=46CEA0
section=15 kind=59 item=30 fn=46F750
section=4 kind=1 item=7 fn=46E3A0
section=4 kind=34 item=1 fn=46A580
section=4 kind=34 item=4 fn=46A580
```

## Chapter 4

```
section=2 kind=31 item=4 fn=46A1C0
section=3 kind=40 item=9 fn=46C570
section=5 kind=4 item=11 fn=465FB0
section=5 kind=4 item=3 fn=465FB0
section=5 kind=4 item=6 fn=465FB0
section=5 kind=4 item=8 fn=465FB0
section=8 kind=34 item=5 fn=46A580
section=9 kind=40 item=19 fn=46C570
```

## Chapter 5

```
section=2 kind=34 item=1 fn=46A580
section=2 kind=34 item=6 fn=46A580
section=2 kind=51 item=4 fn=46EB20
section=5 kind=51 item=6 fn=46EB20
section=5 kind=53 item=6 fn=46EBD0
section=7 kind=70 item=1 fn=4675A0
section=8 kind=12 item=8 fn=467E50
section=8 kind=54 item=5 fn=46EDC0
```

## Chapter 6

```
section=6 kind=12 item=1 fn=467E50
section=6 kind=4 item=1 fn=465FB0
section=8 kind=12 item=3 fn=467E50
```
