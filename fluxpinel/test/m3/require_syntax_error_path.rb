# SyntaxError raised by require / require_relative / load / eval reports the
# managed path string safely under GC stress.
require "tmpdir"

Dir.mktmpdir("fx_req_syntax") do |dir|
  bad = File.join(dir, "bad_syntax.rb")
  File.write(bad, "def broken(\n")
  real_bad = File.realpath(bad)

  r_req = begin
    require bad
  rescue SyntaxError => e
    [e.class, e.path == real_bad || e.path == bad]
  end
  p require_err: r_req

  r_load = begin
    load bad
  rescue SyntaxError => e
    [e.class, e.path == File.expand_path(bad)]
  end
  p load_err: r_load

  r_eval = begin
    eval("def broken(\n", nil, "custom_eval.rb", 1)
  rescue SyntaxError => e
    [e.class, e.path]
  end
  p eval_err: r_eval
end
