#!/usr/bin/env python3
import sys
import chess
from PyQt6.QtCore import Qt
from PyQt6.QtWidgets import QApplication, QGridLayout, QLabel, QMainWindow, QMessageBox, QPushButton, QVBoxLayout, QWidget

PIECES = {'K':'♔','Q':'♕','R':'♖','B':'♗','N':'♘','P':'♙','k':'♚','q':'♛','r':'♜','b':'♝','n':'♞','p':'♟'}

class Window(QMainWindow):
    def __init__(self):
        super().__init__(); self.board=chess.Board(); self.selected=None
        self.setWindowTitle('BND Chess'); self.resize(560,610)
        root=QWidget(); self.setCentralWidget(root); layout=QVBoxLayout(root)
        self.status=QLabel(); layout.addWidget(self.status)
        grid=QGridLayout(); grid.setSpacing(0); layout.addLayout(grid); self.buttons={}
        for row in range(8):
            for col in range(8):
                square=chess.square(col,7-row); button=QPushButton(); button.setMinimumSize(54,54)
                button.clicked.connect(lambda checked=False,s=square:self.click(s)); grid.addWidget(button,row,col); self.buttons[square]=button
        reset=QPushButton('Новая партия'); reset.clicked.connect(self.reset); layout.addWidget(reset); self.draw()
    def reset(self): self.board.reset(); self.selected=None; self.draw()
    def click(self,square):
        piece=self.board.piece_at(square)
        if self.selected is not None:
            move=chess.Move(self.selected,square)
            if self.board.piece_at(self.selected).piece_type==chess.PAWN and chess.square_rank(square) in (0,7): move.promotion=chess.QUEEN
            if move in self.board.legal_moves:
                self.board.push(move); self.selected=None; self.draw(); return
        self.selected=square if piece and piece.color==self.board.turn else None; self.draw()
    def draw(self):
        outcome=self.board.outcome(claim_draw=True)
        if outcome:
            text='Ничья' if outcome.winner is None else ('Победили белые' if outcome.winner else 'Победили чёрные')
        else: text=('Ход белых' if self.board.turn else 'Ход чёрных') + (' — шах!' if self.board.is_check() else '')
        self.status.setText(text)
        for square,button in self.buttons.items():
            piece=self.board.piece_at(square); button.setText(PIECES[piece.symbol()] if piece else '')
            color='#e8d5b5' if (chess.square_file(square)+chess.square_rank(square))%2 else '#8b684c'
            if square==self.selected: color='#e5c450'
            button.setStyleSheet('font-size: 38px; color: #111; background: '+color+'; border: 0;')
app=QApplication(sys.argv); window=Window(); window.show(); sys.exit(app.exec())
