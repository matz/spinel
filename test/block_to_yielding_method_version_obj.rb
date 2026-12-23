class B; def get = 1; end
b = B.new
def run; yield; end
p run { b.get }
class B; def get = 2; end
p run { b.get }
