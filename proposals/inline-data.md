# rationale

data and code can be separated, and it is sometimes better to be.
it can eliminate hard-coded complex branches and make the code much simpler.

but loding data from files is not an easy task. there are all sorts of formts, starting from binary to human-readible formats. speaking of human readible formats, there are a bunch of them. json, yaml, toml, html, xml and so on.

al will provide its own human-readible data format and a binary format.
also, it provides serialization and de-serialization backend so any type of format can be easily serialized.

so, you define how the data looks in al, and you can de-serialize virtually any format from a file to memory.

character.al
```
character: struct {
    stats
    Name index addr u8
    Default Items index array item
}

item: struct {
    stats
    Name addr u8
    Sell Price u32
}

stats: struct {
    Hp u32
    Mp u32
    Atk u32
}
```


Warrior :: character vector.find Key is "Warrior"



character.xml
```
<Character Name="Warrior" Hp="100" Mp="50">
    <Item Name="Sword" Atk="5"/>
</>

<Character Name="Warrior" Hp="100" Mp="50">
    <Item Sword>
</>

<Item Name="Sword" Atk="5"/>
```

character.csv
```
Name, Hp, Mp, Items
Warrior, 100, 50, { Sword, Default Armor }

```

character.aldat

```
character:
    Warrior { Hp 100, Mp 50, Items { Sword, Default Armor } }

    Magician {
        Hp 70
        Mp 200
        Items { Staff, Cloth Armor }
    
    }

item:
    Sword { Atk 5 }
    Staff { Atk 2, Magic 7 }

    Default Armor { Hp 100 }
    Cloth Armor { Hp 300 }

    End Game Staff {
        Hp 2, Magic 100,
        Magic Hit 200
        OnHitEffect EndGameStaff
    }

effects:
    End Game Staff "VFX_EndGameStaff_Hit.fx"

```

aos style

hp: struct { u32 }
mp: struct { u32 }
hit_effects: struct { addr u8 }


```
hp:
    Warrior 100
    Magician 200

    DefaultArmor 100
    ClothArmor 30

    EndGameStaff 2

mp:
    Magician 200
    EndGameStaff 20

hit effects:
    EndGameStaff "VFX_EndGameStaff_Hit.fx"
```

the `character`s and `items` will be loaded as array of characters and items. each in immutable data section.

if a character reference an item, it will 




