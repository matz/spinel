class K
  def self.method_missing(n, *a)
    puts "called #{n}"
    "s"
  end
end
p defined?([K.foo])
p defined?({K.foo => 1})
p defined?(K.foo)
