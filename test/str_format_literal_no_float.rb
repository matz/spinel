# A literal format with no float conversion (%f %e %E %g %G %a %A) calls the
# float-free copy of String#%'s body (sp_str_format_polyarr_nf), so a program
# whose formats are all such literals links no float parser or printer. Every
# other conversion, flag and reference has to format as before.

h = { n: 42, s: "ab", neg: -7, sym: :k }
v = [h[:n], h[:s], h[:neg]]

puts "%d|%5d|%-5d|%05d|%+d|% d" % [h[:n], h[:n], h[:n], h[:n], h[:n], h[:n]]
puts "%x|%X|%#x|%o|%#o|%b|%#b|%B" % [255, 255, 255, 8, 8, 5, 5, 5]
puts "%s|%-4s|%4s|%.1s|%p|%c|%c" % [h[:s], h[:s], h[:s], h[:s], h[:s], 65, "zed"]
puts "%i and %u" % [h[:neg], h[:n]]
puts "%*d|%-*d|" % [6, h[:n], 6, h[:n]]
puts "%2$s %1$s %2$s" % ["a", "b"]
puts "%<n>05d %{s} %<sym>s" % h
puts "100%% of %d" % [h[:n]]
puts "%s-%s-%s" % v
puts "%d" % h[:n]
puts "%s" % [nil]
puts "%p" % [h[:sym]]

# Kernel#format, printf and $stdout.printf take the same copy
puts format("%03d:%s", h[:n], h[:s])
printf("%d-%x\n", h[:n], h[:n])
$stdout.printf("[%5s]\n", h[:s])

begin
  "%d" % ["x"]
rescue ArgumentError => e
  puts "ArgumentError: #{e.message}"
end
