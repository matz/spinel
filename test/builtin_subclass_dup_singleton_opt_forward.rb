# spinel: share
# Singleton overrides of builtin methods with optional parameters still
# fall back to the inherited builtin on dup when every call passes the
# same plain argument count (including omitting a literal default that
# differs from the builtin's own default).
class PadWord < String; end
pw = PadWord.new("abc")
def pw.ljust(n, pad = " ") = super + "!"
def pw.center(n, pad = " ") = super + "!"
def pw.rjust(n, pad = "-") = super
p [pw.ljust(5, "*"), pw.dup.ljust(5, "*"), pw.dup.send(:ljust, 5, "*")]
p [pw.center(5, "*"), pw.dup.center(5, "*")]
p [pw.rjust(5), pw.dup.rjust(5)]

class OptList < Array; end
ol = OptList.new([1, 2, 3])
def ol.join(sep = "-") = super
def ol.rotate(n = 1) = super + [9]
p [ol.join, ol.dup.join]
p [ol.rotate(1), ol.dup.rotate(1)]

class OptSpan < Range; end
os = OptSpan.new(1, 5)
def os.first(n = 1) = super + [99]
p [os.first(2), os.dup.first(2)]

class OptStamp < Time; end
ot = OptStamp.new(2026, 1, 2, 3, 4, 5)
def ot.strftime(fmt = "%Y") = "sg:" + super
def ot.round(n = 0) = super + 10
p [ot.strftime("%m-%d"), ot.dup.strftime("%m-%d")]
p [ot.round(0).sec, ot.dup.round(0).sec]
