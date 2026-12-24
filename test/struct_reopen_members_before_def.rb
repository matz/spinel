T = Struct.new(:z)
def tm = T.members
p tm
class T; def self.members = [:late]; end
p tm
