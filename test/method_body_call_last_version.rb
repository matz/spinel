class B; def get = 1; end
class C; def get = 3; end
def run(x) = x.get
x = ARGV.empty? ? B.new : C.new
p x.get
p run(x)
class B; def get = 2; end
p x.get
p run(x)
