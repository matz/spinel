class Array
  def include?(value)
    puts "called"
    true
  end
end
puts "custom" if %w[jruby rubinius].include?(RUBY_ENGINE)
