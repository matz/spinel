# warn when the program removed the Warning constant
$stderr = $stdout
Object.send(:remove_const, :Warning)
warn "plain"
warn "two", "lines"
begin
  warn "x", category: :deprecated
rescue NameError => e
  puts e.class, e.message
end
