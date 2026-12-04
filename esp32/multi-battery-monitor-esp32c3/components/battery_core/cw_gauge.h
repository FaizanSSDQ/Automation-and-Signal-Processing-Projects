/*
 * cw_gauge.h -- MAX17262 register map and the pure maths around it:
 * raw register -> engineering units, and EZ-config / alert register values.
 *
 * The MAX17262 senses current internally (no external sense resistor), so the
 * register LSBs are fixed:
 *   VCell      78.125 uV        Current/AvgCurrent  156.25 uA (signed)
 *   RepCap etc  0.5 mAh         RepSOC              1/256 %
 *   Temp       1/256 degC       Cycles              1 % of a cycle
 *   TTE / TTF  5.625 s          IChgTerm            156.25 uA
//
// ------------------------------------------------------------------
//  © 2026 Faizan Saleem Siddiqui. All rights reserved.
//  Rights to this code are reserved by the author and the client.
//  Request Full Access to Author: Faizan Saleem Siddiqui
//  Email: faizansaleemsdq@yahoo.com
//  (115 of 128 lines of this file are hidden by the author)
// ------------------------------------------------------------------
//
}
#endif
#endif /* CW_GAUGE_H */
