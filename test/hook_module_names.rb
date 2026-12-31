module Public__spinel_hook_defs_A
  def from_extension = 1
end
class Server
  extend Public__spinel_hook_defs_A
  def self.direct = 2
end
p Server.singleton_methods(false).sort
p Server.methods(false).sort
p Server.singleton_methods.sort

module Hooks
  def self.included(base)
    def base.created = 3
  end
end

class Client
  include Hooks
  extend Public__spinel_hook_defs_A
end

p Client.singleton_methods(false).sort
p Client.methods(false).sort
p Client.singleton_methods.sort
