# `klass::Errno` on a Class value read the top-level module Errno, the
# constant of that name alone, where CRuby reads the Errno class's own
# number: x::Errno for x = Errno::EINVAL is 22, as Errno::EINVAL::Errno is.
x = Errno::EINVAL
p x::Errno, Errno::EINVAL::Errno, x::Errno + 1
@k = Errno::ENOENT
p @k::Errno
def num(c) = c::Errno
p num(Errno::EINVAL), num(Errno::ENOENT)
p [Errno::EINVAL, Errno::ENOENT, Errno::EACCES].map { |c| c::Errno }
class MyErr < Errno::ENOENT; end
p num(MyErr)
e = SystemCallError.new("foo", @k::Errno)
p e.class, @k === e, @k === SystemCallError.new("foo", @k::Errno + 1), e.errno == @k::Errno
begin
  num(SystemCallError)
rescue NameError => err
  p err.message
end
begin
  num(String)
rescue NameError => err
  p err.message
end

# A class of the program named into Errno that is no exception has no Errno constant.
class Errno::Mine; end
begin; num(Errno::Mine); rescue NameError => err; p err.message; end

# An anonymous class shows as Ruby prints it.
anon = Class.new
begin; num(anon); rescue NameError => err; p err.message.sub(/0x\h+/, "0x..."), err.name; end

# A long chain of subclasses still reaches the Errno class.
class Deep0 < Errno::ENOENT; end
class Deep1 < Deep0; end
class Deep2 < Deep1; end
class Deep3 < Deep2; end
class Deep4 < Deep3; end
class Deep5 < Deep4; end
class Deep6 < Deep5; end
class Deep7 < Deep6; end
class Deep8 < Deep7; end
class Deep9 < Deep8; end
class Deep10 < Deep9; end
class Deep11 < Deep10; end
class Deep12 < Deep11; end
class Deep13 < Deep12; end
class Deep14 < Deep13; end
class Deep15 < Deep14; end
class Deep16 < Deep15; end
class Deep17 < Deep16; end
class Deep18 < Deep17; end
class Deep19 < Deep18; end
class Deep20 < Deep19; end
class Deep21 < Deep20; end
class Deep22 < Deep21; end
class Deep23 < Deep22; end
class Deep24 < Deep23; end
class Deep25 < Deep24; end
class Deep26 < Deep25; end
class Deep27 < Deep26; end
class Deep28 < Deep27; end
class Deep29 < Deep28; end
class Deep30 < Deep29; end
class Deep31 < Deep30; end
p num(Deep31)

# The NameError's receiver is the class asked.
begin; num(Errno::Mine); rescue NameError => err; p err.receiver, err.name; end
begin; num(anon); rescue NameError => err; p err.receiver.equal?(anon); end
