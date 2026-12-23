# The second argument installs the accessor only on the middle pass.
# Its name must not affect the first argument until the following pass.
class Other
end
class Host
  k = ARGV.empty? ? Other : Host
  i = 0
  while i < 3
    p((begin
      k.instance_method("fresh_field_xyz").bind_call(nil)
    rescue NameError => e
      e.name
    end), (begin
      attr_writer "fresh_field_xyz" if i == 1
      :done
    end))
    i += 1
  end
end
