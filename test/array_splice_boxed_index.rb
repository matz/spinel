class Example
  @@a = ARGV.empty? ? nil : [0, :end]

  def self.run(effect)
    z = ARGV.length
    x = ARGV.empty? ? 42 : "abc"
    if effect
      @@a[0, puts("length")] = x
    else
      @@a[1 / z, 0] = x
    end
  rescue => e
    p e.class
  end
end

Example.run(false)
Example.run(true)
