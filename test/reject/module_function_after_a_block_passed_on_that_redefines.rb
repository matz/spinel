# A block passed on in the body that holds a module_function is the
# body's caller's, which an ask of the statements between the def and the
# word does not read: here it redefines item before module_function
# copies it, so the copy still may be another def's, refused.
module M
  def self.relay
    yield
  end

  def self.setup(&b)
    def item = :old
    relay(&b)
    module_function :item
  end
end

M.setup { M.module_eval { def item = :new } }
p M.item
