module SecondM; def second = 2; end
::SecondN = SecondM
class SecondC; include SecondN; end
