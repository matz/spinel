# spinel: int64
class C; def send(d) = "C #{d}"; end
def pick(i) = [C.new, Time.at(0).utc, 7][i]
p((pick(1).send(:size) rescue $!.class))
p((pick(1).send(:length) rescue $!.class))
p((pick(2).send(:size) rescue $!.class))
p((pick(2).send(:length) rescue $!.class))
