# A run-time pattern may return capture rows or whole matches.
PAIR = Regexp.new('(\w+)=(\d+)')
WORD = Regexp.new('\w+')
"size=15".scan(PAIR).each { |key, value| p key, value }
"size".scan(WORD).each { |word, extra| p word, extra }

TOKEN = /(\w+)/
PARAM = /#{TOKEN.source}(?:=#{TOKEN.source})?/
params = "gzip size=15 flag".scan(PARAM)
p params.shift.first
params.each { |key, value| p key, value }
