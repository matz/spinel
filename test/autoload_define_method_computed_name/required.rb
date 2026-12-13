module AdmcRequired
  def self.register(name)
    define_method(name) {}
  end
end
