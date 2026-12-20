# The size of a path in the binary is the table's: a path that the table
# does not have is no file, whatever the disk has under the same name (the
# binary never queries the disk for its paths). The answer is
# missing_size.rb.expected, since no disk has these paths.
absent = "/@fluxpinel/app/absent.rb"
p File.size?(absent), File.zero?(absent), File.empty?(absent)
helper = "/@fluxpinel/app/sub/helper.rb"
p File.size?(helper) > 0, File.zero?(helper), File.empty?(helper)
empty = "/@fluxpinel/app/sub/empty.rb"
p File.size?(empty), File.zero?(empty), File.empty?(empty)
