require_relative 'util_strdup'

p CextUtilStrdup.twice("ab")
p CextUtilStrdup.twice("")
p CextUtilStrdup.twice("xyz").bytesize
