def check(object)
  if %w[jruby rubinius].include?(RUBY_ENGINE)
    object.singleton_class.include?(Comparable)
  elsif ["ruby", "spinel"].include?(RUBY_ENGINE)
    :plain
  else
    object.singleton_class.include?(Kernel)
  end
end
p check(1)

def choices
  puts "choices"
  "unused"
end
p :found if ["ruby", "spinel", choices].include?(RUBY_ENGINE)

p :absent unless %w[jruby rubinius].include?(RUBY_ENGINE)
p :escaped if ["ru\x62y", "spi\x6eel"].include?(RUBY_ENGINE)
