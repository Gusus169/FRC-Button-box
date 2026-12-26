<div align="center">
  
# **FRC Button Box**



<img width="1000" height="750" alt="image" src="https://github.com/Gusus169/FRC-Button-box/blob/main/assets/Banner1.png" />

<img width="1000" height="750" alt="image" src="https://github.com/Gusus169/FRC-Button-box/blob/main/assets/Banner2.png" />

</div>


Reliability is critical in FIRST Robotics Competition (FRC), especially during matches where a single equipment failure can affect an entire game. One component that many teams depend on is a button box, which provides drivers with quick access to robot functions that would otherwise be difficult to control through a standard controller alone. Rather than relying on a commercially available solution, I decided to design a custom button box PCB tailored to my team's needs.

The goal of this project was to create a professional, competition-ready button box featuring plug-in terminals, an OLED display for testing and diagnostics, an indicator LED, and a large logo of my FRC Team 5402, Wreckless Robotics, integrated directly into the PCB design. Throughout the project, I researched existing button boxes used by other FRC teams, selected components through DigiKey, designed the schematic in KiCad, created the PCB layout, and prepared the board for manufacturing. Along the way, I learned more about PCB design, component libraries, footprint management, routing techniques, and design-for-manufacturing considerations.

This repository documents the complete development process, including planning, schematic design, PCB layout, manufacturing files, and project documentation. The finished design will be used to support driver practice and competition preparation for Team 5402 while providing a reliable and maintainable control interface for future seasons.

<div align="center">

## **Key Features**

</div>


- Large Team Logo (very important)
- Flexibility – features 30 independent ports where buttons can be plugged in; no fixed sequence required, just plug-and-play

- Buttons can be swapped or replaced within a minute
  
- Uses a Raspberry Pi Pico (RP2040), allowing buttons to be programmed as needed for different FRC sessions

- Supports advanced logic such as button pairing and conditional inputs

- Designed for reliability – minimal excess components, reducing potential points of failure

- Includes an indicator LED for button box status

- Features a 0.91" OLED display for individual button testing and diagnostics

- Includes mounting holes to securely fasten the PCB in an enclosure or driver station setup

<div align="center">

## Schematic 


<img width="1100" height="757" alt="Screenshot 2026-06-06 205502" src="https://github.com/Gusus169/FRC-Button-box/blob/main/assets/Schematic.png" />


## Front Copper Layer






<img width="1022" height="571" alt="Screenshot 2026-06-06 205647" src="https://github.com/Gusus169/FRC-Button-box/blob/main/assets/Front_copper.png" />


## Back Copper Layer


<img width="1012" height="560" alt="Screenshot 2026-06-06 205707" src="https://github.com/Gusus169/FRC-Button-box/blob/main/assets/Back_copper.png" />


</div>


# BOM

| Qty | Component                | Value / Part Number        | Price | links|
| --- | ------------------------ | -------------------------- | ----- |-------------------------- |
| 1   | OLED Display             | SSD1306 0.91" 128×32       | $2.31 |[Link](https://www.lcsc.com/product-detail/C5248081.html?s_z=n_q_C5248081&globalKeyword=C5248081)|
| 1   | RGB led                  | SK6812MINI-E               | $0.41 | [Link](https://www.lcsc.com/product-detail/C5149201.html?s_z=n_q_C5149201&globalKeyword=C5149201)|
| 30  | Diode                    | 1N4148W                    | $0.66 |[Link](https://www.lcsc.com/product-detail/C917030.html?s_z=n_q_C917030&globalKeyword=C917030)|
| 6   | Terminal Block Connector | Phoenix 1792944            | $2.66 |[Link](https://www.lcsc.com/product-detail/C409141.html?s_z=n_q_C409141&globalKeyword=C409141)|
| 1   | Resistor                 | 330 Ω                      | $0.59 |[Link](https://www.lcsc.com/product-detail/C325809.html?s_z=n_q_C325809&globalKeyword=C325809)|
| 1   | Forge Dev Board          | My own custom designed Pi Pico | - |[Link](https://github.com/Gusus169/FORGE-V1.0)|
| 2   | 20 pin Connector socket  |          -               | $0.55 | [Link](https://www.lcsc.com/product-detail/C25503124.html?s_z=n_q_C25503124&globalKeyword=C25503124)|
| 1   | 3 pin Connector socket     |             -               | $0.44 | [Link](https://www.lcsc.com/product-detail/C42431859.html?s_z=n_q_C42431859&globalKeyword=C42431859)|
|     |                          |  Total |	$7.62|



# License

Apache License 2.0
