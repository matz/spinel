module Stop; def try_convert(x); :unused; end; undef try_convert; end
class String; extend Stop; class << self; alias convert try_convert; end; end
p String.convert("ok")
