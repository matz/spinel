# An &value on an output call whose value is used is refused where the program takes away Symbol#to_proc: CRuby raises TypeError for the Symbol in the variable.
class Symbol; undef_method :to_proc; end
def show(s) = puts("a", &s)
$stdout.puts show(:to_s).inspect
