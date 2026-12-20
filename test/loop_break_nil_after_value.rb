p loop { begin; break 1; ensure; break; end }
p loop { begin; break "old"; ensure; break; end }
p loop { begin; break; ensure; break 5; end }

[true, false].each do |stop|
  p loop { break if stop; break 1.25 }
  p loop { break 0 if stop; break nil }
  p loop { break (p :nil; nil) if stop; break 3 }
end
p loop { begin; break "old"; ensure; break (p :replace; nil); end }
