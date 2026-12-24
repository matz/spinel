class K
  def self.setup = (def mm = :m)
end
p((K.instance_method(:mm).name rescue $!.class))
K.setup
p((K.instance_method(:mm).name rescue $!.class))
