# CRuby raises ArgumentError: File.expand_path does not cut the path at the null
# byte.
load File.expand_path("../load_path_null_byte.rb\0x.rb", __FILE__)
