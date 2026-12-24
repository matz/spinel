class K24
  def self.instance_methods(*a)
    super + [:q]
  end
end
p K24.instance_methods(false)
