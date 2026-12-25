def c; yield; $~ && $~[0]; end
p c { "q" =~ /q/ }
p $~ && $~[0]
