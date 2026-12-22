Attribute VB_Name = "FDPricer"
'==============================================================================
' FDPricer.bas : Excel / VBA user interface of the Crank-Nicolson pricer.
'
' The numerical work is done in C++ (libfdpricer_excel.dylib on Mac,
' fdpricer_excel.dll on Windows). VBA only:
'   1. reads the inputs on sheet "Pricer",
'   2. calls the C function fdp_price through a Declare statement,
'   3. writes the results and the curves (sheet "Curves") and refreshes charts.
'
' First use: run the macro BuildInterface once (it creates the two sheets, the
' button and the three charts), then save the workbook as .xlsm.
'==============================================================================
Option Explicit

' ---------------------------------------------------------------------------
' Location of the compiled library. Declare needs a LITERAL absolute path.
' Mac Excel is sandboxed: see README.md, section "Excel on Mac", for the folder.
' /Library/Application Support/Microsoft/ is readable by Excel (tested on Mac).
' If it fails on another Mac, use the Excel container folder
' /Users/<you>/Library/Containers/com.microsoft.Excel/Data/ instead.
' ---------------------------------------------------------------------------
#If Mac Then
    Private Declare PtrSafe Function fdp_ping Lib "/Library/Application Support/Microsoft/libfdpricer_excel.dylib" () As Long
    Private Declare PtrSafe Function fdp_price Lib "/Library/Application Support/Microsoft/libfdpricer_excel.dylib" ( _
        ByVal isCall As Long, ByVal isAmerican As Long, _
        ByVal valuationDate As Double, ByVal maturityDate As Double, _
        ByVal strike As Double, ByVal spot As Double, ByVal volatility As Double, _
        ByVal nRates As Long, ByRef rateDates As Double, ByRef rates As Double, _
        ByVal N As Long, ByVal M As Long, ByVal sMax As Double, _
        ByVal rannacherSteps As Long, ByVal americanMethod As Long, _
        ByRef results As Double, ByRef spots As Double, ByRef values As Double, ByRef deltas As Double, _
        ByRef boundaryTimes As Double, ByRef boundarySpots As Double) As Long
    Private Declare PtrSafe Function fdp_black_scholes Lib "/Library/Application Support/Microsoft/libfdpricer_excel.dylib" ( _
        ByVal isCall As Long, ByVal valuationDate As Double, ByVal maturityDate As Double, _
        ByVal strike As Double, ByVal spot As Double, ByVal volatility As Double, _
        ByVal nRates As Long, ByRef rateDates As Double, ByRef rates As Double, _
        ByRef results As Double) As Long
    Private Declare PtrSafe Function fdp_average_rate Lib "/Library/Application Support/Microsoft/libfdpricer_excel.dylib" ( _
        ByVal valuationDate As Double, ByVal maturityDate As Double, _
        ByVal nRates As Long, ByRef rateDates As Double, ByRef rates As Double) As Double
    Private Declare PtrSafe Function fdp_last_error Lib "/Library/Application Support/Microsoft/libfdpricer_excel.dylib" ( _
        ByRef buffer As Byte, ByVal bufferLength As Long) As Long
#Else
    ' Windows (64 bit Office): put fdpricer_excel.dll next to the workbook or change the path.
    Private Declare PtrSafe Function fdp_ping Lib "C:\FDPricer\fdpricer_excel.dll" () As Long
    Private Declare PtrSafe Function fdp_price Lib "C:\FDPricer\fdpricer_excel.dll" ( _
        ByVal isCall As Long, ByVal isAmerican As Long, _
        ByVal valuationDate As Double, ByVal maturityDate As Double, _
        ByVal strike As Double, ByVal spot As Double, ByVal volatility As Double, _
        ByVal nRates As Long, ByRef rateDates As Double, ByRef rates As Double, _
        ByVal N As Long, ByVal M As Long, ByVal sMax As Double, _
        ByVal rannacherSteps As Long, ByVal americanMethod As Long, _
        ByRef results As Double, ByRef spots As Double, ByRef values As Double, ByRef deltas As Double, _
        ByRef boundaryTimes As Double, ByRef boundarySpots As Double) As Long
    Private Declare PtrSafe Function fdp_black_scholes Lib "C:\FDPricer\fdpricer_excel.dll" ( _
        ByVal isCall As Long, ByVal valuationDate As Double, ByVal maturityDate As Double, _
        ByVal strike As Double, ByVal spot As Double, ByVal volatility As Double, _
        ByVal nRates As Long, ByRef rateDates As Double, ByRef rates As Double, _
        ByRef results As Double) As Long
    Private Declare PtrSafe Function fdp_average_rate Lib "C:\FDPricer\fdpricer_excel.dll" ( _
        ByVal valuationDate As Double, ByVal maturityDate As Double, _
        ByVal nRates As Long, ByRef rateDates As Double, ByRef rates As Double) As Double
    Private Declare PtrSafe Function fdp_last_error Lib "C:\FDPricer\fdpricer_excel.dll" ( _
        ByRef buffer As Byte, ByVal bufferLength As Long) As Long
#End If

' ---------------------------------------------------------------------------
' Sheet layout (one place to change it)
' ---------------------------------------------------------------------------
Private Const SH_PRICER As String = "Pricer"
Private Const SH_CURVES As String = "Curves"

Private Const C_TYPE As String = "C4"        ' Call / Put
Private Const C_EXERCISE As String = "C5"    ' European / American
Private Const C_MATURITY As String = "C6"    ' date
Private Const C_STRIKE As String = "C7"
Private Const C_T0 As String = "C8"          ' valuation date, default =TODAY()
Private Const C_N As String = "C9"           ' time steps
Private Const C_M As String = "C10"          ' spot points
Private Const C_SMAXMULT As String = "C11"   ' Smax as a multiple of K
Private Const C_SPOT As String = "C12"
Private Const C_VOL As String = "C13"
Private Const C_RANNACHER As String = "C14"
Private Const C_METHOD As String = "C15"     ' Brennan-Schwartz / PSOR
Private Const C_RATES_TOPLEFT As String = "F5"  ' rate table: dates in F, rates in G, until first empty row
Private Const C_OUT_TOPLEFT As String = "C19"   ' price, delta, gamma, theta, rho, vega (FD) ; D = BS ; E = difference
Private Const C_STATUS As String = "C27"

' ===========================================================================
' Main macro (attached to the "Price" button)
' ===========================================================================
Public Sub RunPricer()
    Dim ws As Worksheet: Set ws = ThisWorkbook.Worksheets(SH_PRICER)
    On Error GoTo Failed

    ' ---- 1. Read and check inputs ----
    Dim isCall As Long, isAmerican As Long, method As Long
    isCall = IIf(LCase(Trim(ws.Range(C_TYPE).Value)) = "call", 1, 0)
    isAmerican = IIf(LCase(Trim(ws.Range(C_EXERCISE).Value)) = "american", 1, 0)
    method = IIf(LCase(Trim(ws.Range(C_METHOD).Value)) = "psor", 1, 0)

    Dim t0 As Double, T As Double, K As Double, S0 As Double, sigma As Double, sMax As Double
    If IsEmpty(ws.Range(C_T0).Value) Then t0 = CDbl(Date) Else t0 = CDbl(ws.Range(C_T0).Value)
    T = CDbl(ws.Range(C_MATURITY).Value)
    K = CDbl(ws.Range(C_STRIKE).Value)
    S0 = CDbl(ws.Range(C_SPOT).Value)
    sigma = CDbl(ws.Range(C_VOL).Value)
    sMax = CDbl(ws.Range(C_SMAXMULT).Value) * K

    Dim N As Long, M As Long, nRann As Long
    N = CLng(ws.Range(C_N).Value)
    M = CLng(ws.Range(C_M).Value)
    nRann = CLng(ws.Range(C_RANNACHER).Value)
    If N < 3 Or M < 5 Then Err.Raise vbObjectError + 1, , "Need N >= 3 and M >= 5"

    Dim rateDates() As Double, rates() As Double, nRates As Long
    nRates = ReadRateCurve(ws, rateDates, rates)

    ' ---- 2. Call the C++ library ----
    Dim results(1 To 8) As Double, bsRes(1 To 6) As Double
    Dim spots() As Double, vals() As Double, dels() As Double, bTimes() As Double, bSpots() As Double
    ReDim spots(1 To M): ReDim vals(1 To M): ReDim dels(1 To M)
    ReDim bTimes(1 To N): ReDim bSpots(1 To N)

    Dim tStart As Double: tStart = Timer
    Dim rc As Long
    ' Arrays are passed by giving their FIRST element ByRef: C receives a double*.
    rc = fdp_price(isCall, isAmerican, t0, T, K, S0, sigma, nRates, rateDates(1), rates(1), _
                   N, M, sMax, nRann, method, results(1), spots(1), vals(1), dels(1), bTimes(1), bSpots(1))
    If rc <> 0 Then Err.Raise vbObjectError + 2, , LastError()
    Dim elapsed As Double: elapsed = Timer - tStart

    rc = fdp_black_scholes(isCall, t0, T, K, S0, sigma, nRates, rateDates(1), rates(1), bsRes(1))
    If rc <> 0 Then Err.Raise vbObjectError + 3, , LastError()

    ' ---- 3. Write results ----
    Dim i As Long, outCell As Range: Set outCell = ws.Range(C_OUT_TOPLEFT)
    For i = 1 To 6
        outCell.Offset(i - 1, 0).Value = results(i)
        outCell.Offset(i - 1, 1).Value = bsRes(i)
        outCell.Offset(i - 1, 2).Value = results(i) - bsRes(i)
    Next i
    outCell.Offset(6, 0).Value = fdp_average_rate(t0, T, nRates, rateDates(1), rates(1))
    outCell.Offset(7, 0).Value = results(7)          ' effective Smax (S0 on a node)
    ws.Range(C_STATUS).Value = "OK: " & Format(elapsed, "0.000") & " s (5 PDE solves: price + rho and vega bumps)" & _
        IIf(isAmerican = 1 And method = 1, ", PSOR iterations: " & results(8), "")

    WriteCurves spots, vals, dels, bTimes, bSpots, M, N, isAmerican = 1
    Exit Sub

Failed:
    ws.Range(C_STATUS).Value = "ERROR: " & Err.Description
    MsgBox Err.Description, vbExclamation, "FD Pricer"
End Sub

' Rate curve: dates in column F and rates in column G from row 5 down to the first empty date.
' Rates may be typed as 3% or 0.03 (Excel stores both as 0.03).
Private Function ReadRateCurve(ws As Worksheet, ByRef d() As Double, ByRef r() As Double) As Long
    Dim c As Range: Set c = ws.Range(C_RATES_TOPLEFT)
    Dim n As Long
    Do While Not IsEmpty(c.Offset(n, 0).Value)
        n = n + 1
    Loop
    If n = 0 Then Err.Raise vbObjectError + 4, , "The rate curve is empty (dates in column F, rates in column G)"
    ReDim d(1 To n): ReDim r(1 To n)
    Dim k As Long
    For k = 1 To n
        d(k) = CDbl(c.Offset(k - 1, 0).Value)
        r(k) = CDbl(c.Offset(k - 1, 1).Value)
    Next k
    ReadRateCurve = n
End Function

' Copies curves to sheet "Curves" and points the charts at the new ranges.
Private Sub WriteCurves(spots() As Double, vals() As Double, dels() As Double, _
                        bTimes() As Double, bSpots() As Double, M As Long, N As Long, american As Boolean)
    Dim wc As Worksheet: Set wc = ThisWorkbook.Worksheets(SH_CURVES)
    wc.Range("A2:C100000").ClearContents
    wc.Range("E2:F100000").ClearContents

    ' One write of a 2D array is much faster than M cell writes.
    Dim block() As Double, i As Long
    ReDim block(1 To M, 1 To 3)
    For i = 1 To M
        block(i, 1) = spots(i): block(i, 2) = vals(i): block(i, 3) = dels(i)
    Next i
    wc.Range("A2").Resize(M, 3).Value = block

    ' Exercise boundary: only dates where some node is exercised (value -1 means none).
    Dim nb As Long, bnd() As Variant
    ReDim bnd(1 To N, 1 To 2)
    If american Then
        For i = N To 1 Step -1          ' C++ gives them from maturity backwards; write T0 first
            If bSpots(i) > 0 Then
                nb = nb + 1
                bnd(nb, 1) = bTimes(i): bnd(nb, 2) = bSpots(i)
            End If
        Next i
    End If
    If nb > 0 Then wc.Range("E2").Resize(nb, 2).Value = bnd

    Dim ws As Worksheet: Set ws = ThisWorkbook.Worksheets(SH_PRICER)
    SetSeries ws, "chtPrice", wc.Range("A2").Resize(M, 1), wc.Range("B2").Resize(M, 1)
    SetSeries ws, "chtDelta", wc.Range("A2").Resize(M, 1), wc.Range("C2").Resize(M, 1)
    If nb > 0 Then
        SetSeries ws, "chtBoundary", wc.Range("E2").Resize(nb, 1), wc.Range("F2").Resize(nb, 1)
        ws.ChartObjects("chtBoundary").Chart.ChartTitle.Text = "Exercise boundary S*(t)"
    Else
        ws.ChartObjects("chtBoundary").Chart.ChartTitle.Text = _
            "No exercise boundary (European, or early exercise never optimal)"
        SetSeries ws, "chtBoundary", wc.Range("E2"), wc.Range("F2")
    End If
End Sub

Private Sub SetSeries(ws As Worksheet, chartName As String, xs As Range, ys As Range)
    With ws.ChartObjects(chartName).Chart
        Do While .SeriesCollection.Count > 1
            .SeriesCollection(.SeriesCollection.Count).Delete
        Loop
        If .SeriesCollection.Count = 0 Then .SeriesCollection.NewSeries
        .SeriesCollection(1).XValues = xs
        .SeriesCollection(1).Values = ys
    End With
End Sub

Private Function LastError() As String
    Dim buf(0 To 511) As Byte, n As Long, i As Long, s As String
    n = fdp_last_error(buf(0), 512)
    For i = 0 To n - 1
        s = s & Chr(buf(i))
    Next i
    LastError = s
End Function

' Quick check that Excel can load the library: should display 42.
Public Sub TestLibrary()
    On Error GoTo Failed
    MsgBox "Library loaded, fdp_ping() = " & fdp_ping(), vbInformation, "FD Pricer"
    Exit Sub
Failed:
    MsgBox "Could not load the library: " & Err.Description & vbCrLf & _
           "Check the path in the Declare statements and the README.", vbCritical, "FD Pricer"
End Sub

' ===========================================================================
' BuildInterface: creates the sheets, default inputs, button and charts.
' Run once on an empty workbook, then save as .xlsm.
' ===========================================================================
Public Sub BuildInterface()
    Dim ws As Worksheet, wc As Worksheet
    Set ws = GetOrAddSheet(SH_PRICER)
    Set wc = GetOrAddSheet(SH_CURVES)
    ws.Cells.Clear
    Dim shp As Shape
    For Each shp In ws.Shapes: shp.Delete: Next shp

    ws.Range("B2").Value = "Vanilla option pricer: Crank-Nicolson finite differences (C++), Excel/VBA interface"
    ws.Range("B2").Font.Bold = True: ws.Range("B2").Font.Size = 14

    ' ---- Inputs ----
    ws.Range("B3").Value = "INPUTS": ws.Range("B3").Font.Bold = True
    Dim labels As Variant, defaults As Variant, i As Long
    labels = Array("Contract type", "Exercise", "Maturity date T", "Strike K", "Valuation date T0", _
                   "Time steps N", "Spot points M", "Smax / K", "Spot S0", "Volatility sigma", _
                   "Rannacher steps", "American method")
    defaults = Array("Put", "American", DateAdd("yyyy", 1, Date), 100, "=TODAY()", _
                     500, 601, 3, 100, 0.2, 2, "Brennan-Schwartz")
    For i = 0 To UBound(labels)
        ws.Cells(4 + i, 2).Value = labels(i)
        If VarType(defaults(i)) = vbString And Left$(CStr(defaults(i)), 1) = "=" Then
            ws.Cells(4 + i, 3).Formula = defaults(i)
        Else
            ws.Cells(4 + i, 3).Value = defaults(i)
        End If
    Next i
    AddList ws.Range(C_TYPE), "Call,Put"
    AddList ws.Range(C_EXERCISE), "European,American"
    AddList ws.Range(C_METHOD), "Brennan-Schwartz,PSOR"
    ws.Range(C_MATURITY).NumberFormat = "dd/mm/yyyy"
    ws.Range(C_T0).NumberFormat = "dd/mm/yyyy"
    ws.Range(C_VOL).NumberFormat = "0.00%"
    ws.Range("D11").Formula = "=C11*C7": ws.Range("E11").Value = "<- Smax requested"
    ws.Range("C4:C15").Interior.Color = RGB(255, 242, 204)   ' input cells in light yellow

    ' Rate curve example: r(T0) = 2%, 3% in six months, 3.5% at maturity.
    ws.Range("F3").Value = "RATE CURVE r(t) (piecewise linear)": ws.Range("F3").Font.Bold = True
    ws.Range("F4").Value = "Date t_k": ws.Range("G4").Value = "r(t_k)"
    ws.Range("F5").Formula = "=C8": ws.Range("G5").Value = 0.02
    ws.Range("F6").Formula = "=EDATE(C8,6)": ws.Range("G6").Value = 0.03
    ws.Range("F7").Formula = "=C6": ws.Range("G7").Value = 0.035
    ws.Range("F5:F20").NumberFormat = "dd/mm/yyyy"
    ws.Range("G5:G20").NumberFormat = "0.00%"
    ws.Range("F5:G7").Interior.Color = RGB(255, 242, 204)

    ' ---- Outputs ----
    ws.Range("B17").Value = "OUTPUTS at S0, T0": ws.Range("B17").Font.Bold = True
    ws.Range("C18").Value = "Finite differences"
    ws.Range("D18").Value = "Black-Scholes European (avg rate)"
    ws.Range("E18").Value = "FD - BS"
    labels = Array("Price", "Delta", "Gamma", "Theta (per year)", "Rho (parallel shift)", "Vega", _
                   "Average rate r_bar", "Effective Smax (S0 on a node)")
    For i = 0 To UBound(labels)
        ws.Cells(19 + i, 2).Value = labels(i)
    Next i
    ws.Range("C19:E24").NumberFormat = "0.000000"
    ws.Range("C25").NumberFormat = "0.0000%"
    ws.Range("B27").Value = "Status"
    ws.Range("B29").Value = "Note: for an American option the BS column is the EUROPEAN value; the difference is the early exercise premium."
    ws.Range("B29").Font.Italic = True
    ws.Columns("B").ColumnWidth = 30
    ws.Columns("C:E").ColumnWidth = 18
    ws.Columns("F:G").ColumnWidth = 13

    ' ---- Button ----
    Dim btn As Shape
    Set btn = ws.Shapes.AddShape(msoShapeRoundedRectangle, ws.Range("I4").Left, ws.Range("I4").Top, 140, 40)
    btn.Name = "btnPrice"
    btn.TextFrame2.TextRange.Text = "Price"
    btn.TextFrame2.TextRange.Font.Size = 16
    btn.OnAction = "RunPricer"

    ' ---- Curves sheet + charts ----
    wc.Cells.Clear
    wc.Range("A1:C1").Value = Array("S", "P(S,T0)", "Delta(S,T0)")
    wc.Range("E1:F1").Value = Array("Date t", "S*(t)")
    wc.Range("E:E").NumberFormat = "dd/mm/yyyy"

    Dim chartTop As Double, chartLeft As Double
    chartTop = ws.Range("B31").Top: chartLeft = ws.Range("B31").Left
    AddChart ws, "chtPrice", "Option price P(S, T0)", "S", "P", chartLeft, chartTop
    AddChart ws, "chtDelta", "Delta(S, T0)", "S", "Delta", chartLeft + 370, chartTop
    AddChart ws, "chtBoundary", "Exercise boundary S*(t)", "t", "S*", chartLeft + 740, chartTop
    ws.ChartObjects("chtBoundary").Chart.Axes(xlCategory).TickLabels.NumberFormat = "mm/yy"

    ws.Activate
    MsgBox "Interface built. Click 'Price' (or run RunPricer). Save the workbook as .xlsm.", vbInformation
End Sub

Private Function GetOrAddSheet(sheetName As String) As Worksheet
    On Error Resume Next
    Set GetOrAddSheet = ThisWorkbook.Worksheets(sheetName)
    On Error GoTo 0
    If GetOrAddSheet Is Nothing Then
        Set GetOrAddSheet = ThisWorkbook.Worksheets.Add(After:=ThisWorkbook.Worksheets(ThisWorkbook.Worksheets.Count))
        GetOrAddSheet.Name = sheetName
    End If
End Function

Private Sub AddList(cell As Range, items As String)
    cell.Validation.Delete
    cell.Validation.Add Type:=xlValidateList, AlertStyle:=xlValidAlertStop, Formula1:=items
End Sub

Private Sub AddChart(ws As Worksheet, chartName As String, chartTitle As String, xTitle As String, yTitle As String, _
                     posLeft As Double, posTop As Double)
    Dim co As ChartObject
    Set co = ws.ChartObjects.Add(posLeft, posTop, 360, 240)
    co.Name = chartName
    With co.Chart
        .ChartType = xlXYScatterLinesNoMarkers
        .HasTitle = True
        .ChartTitle.Text = chartTitle
        .HasLegend = False
        .Axes(xlCategory).HasTitle = True
        .Axes(xlCategory).AxisTitle.Text = xTitle
        .Axes(xlValue).HasTitle = True
        .Axes(xlValue).AxisTitle.Text = yTitle
    End With
End Sub
