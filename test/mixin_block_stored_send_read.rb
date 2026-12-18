# A literal public_send of instance_variable_get reads the block a method stored: the block runs on the class, and
# the included module's hook fires for it.
module M
  def self.included(base) = (puts "M into #{base}")
end

class PublicSendGet
  def self.run(&b)
    @blk = b
  end
  run { include M }
  public_send(:instance_variable_get, :@blk).call
end
