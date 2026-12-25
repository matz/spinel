# An Enumerator over a respond_to_missing?(...) no call names would not hand
# its block on, so the forwarder stays refused.
class Proxy
  def respond_to_missing?(...) = [1].each_slice(...)
end

Proxy.new.enum_for(:respond_to_missing?, 1).each { |x| p x }
