# File.realdirpath of a name that is not there on Windows: its directory
# is the one before the last "/" or "\", and that of a name just under a
# drive's root is the root ("C:/x" is in "C:/", not in "C:", the working
# directory of drive C). windows.yml runs this under CRuby and as a
# program spinel compiled, and compares the two outputs.
#
# "/x" and "\x" are left out: CRuby answers "/x", where spinel's realpath
# spells the drive it resolved ("C:/x").
B = 92.chr
drive = Dir.pwd[0, 2]
names = ["#{drive}/paths_nope", "#{drive}#{B}paths_nope",
         "#{drive}/Windows/paths_nope", "#{drive}#{B}Windows#{B}paths_nope",
         "paths_nope", "./paths_nope", ".#{B}paths_nope",
         "#{drive}/", "#{drive}/Windows"]
names.each do |n|
  puts "#{n}: #{File.realdirpath(n).inspect}"
end
