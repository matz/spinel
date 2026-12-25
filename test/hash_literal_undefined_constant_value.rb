# A Hash literal whose value is a constant the program does not define, or a
# call on one, raises CRuby's NameError where it runs. It was refused as a
# literal of no key and value type, without the constant's name, or, beside
# an Integer value, wrote C that did not compile.
def name_error
  yield
rescue NameError => e
  puts e.message
end

name_error { p({ 0 => Missing1.new }) }
name_error { p({ 0 => 1, 1 => Missing2.new }) }
name_error { p({ "a" => Missing3 }) }
name_error { p({ "a" => "b", "c" => Missing4.find(1).title }) }
name_error { p({ a: Missing5::Inner.new(2) }) }
name_error { p({ 1.5 => Missing6.new, 2.5 => nil }) }
name_error do
  rows = { 0 => Missing7.new }
  puts rows.size
end

def rows(ok) = ok ? { 0 => 2 } : { 0 => Missing8.new }
puts rows(true)[0]
name_error { rows(false) }
