# A literal stream that names a namespaced class (M::K) names it as the
# loader registers it: its objects list their ivars in the stream's order.
module M
  class K
    def initialize = (@a = 1; @b = 2)
  end
end
o = Marshal.load("\x04\bo:\tM::K\a:\a@bi\x06:\a@ai\a")
p o.instance_variables
p M::K.new.instance_variables
p Marshal.load(Marshal.dump(M::K.new)).instance_variables
