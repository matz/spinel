require_relative "memhash"
p MemHash.matches("key\0tail")
p MemHash.matches("key\0fail")
p MemHash.matches("key")
p MemHash.matches("")
