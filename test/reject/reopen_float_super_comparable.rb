# spinel: reject-unsupported: super in a reopened Float or Integer ==, eql? or equal? is not supported
class Float; def ==(o) = (0; super); end
p 0.0 == -0.0, 1.0 == 1, 2.5 == 2.5r, 1.5 == 2.5, 1.5 == 1.5
x = 0.0 / 0.0
p x == x, x == 0.0 / 0.0
