# A Proc passed with & runs only on invalid sequences. Arguments are
# evaluated even if dispatch on a non-String will fail.
blk = proc { |bad| "<#{bad.bytes.first}>" }
["ok", "a\xffb", :other].each do |s|
  begin
    p s.scrub(&blk)
    p s.scrub(nil, &blk)
    p s.scrub("!", &nil)
  rescue StandardError => e
    p e.class.name
  end
  events = []
  begin
    p s.scrub((events << :argument; nil)) { "?" }
  rescue StandardError => e
    p e.class.name
  end
  p events
end
