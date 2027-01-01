# spinel: share
# Unrelated send with args does not disable the 0-arg optional literal
# fallback when every call to the singleton method omits the argument.
class OptWord < String; end
class OptHelper
  def tag(x) = x
end
ow = OptWord.new("abc")
def ow.size(n = 1) = 42
p [ow.size, ow.dup.size, ow.dup.send(:size), ow.dup.public_send(:size), OptHelper.new.send(:tag, :ok)]
