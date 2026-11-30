# spinel: wasm-abort-raises: Reentry
# spinel: wasm-abort-flags: -g
# (the full uncaught report, which a -g build keeps, reads #message once)
class Reentry < StandardError
  def message
    puts "report once"
    raise Reentry
  end
end

raise Reentry
