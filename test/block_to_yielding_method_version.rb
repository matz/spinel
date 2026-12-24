def f = 1
def run; yield; end
p run { f }
def f = 2
p run { f }
