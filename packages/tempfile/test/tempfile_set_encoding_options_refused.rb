# spinel: not-cruby -- CRuby accepts encoding options on set_encoding; Spinel's Tempfile#set_encoding raises NotImplementedError (IO#set_encoding refuses options).
require "tempfile"

t = Tempfile.new(["probe", ".bin"])
begin
  t.set_encoding("UTF-8", invalid: :replace)
rescue NotImplementedError => e
  puts e.message
end
t.close!
