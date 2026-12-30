import re

aubiodefvalue = {
    # we have some clean up to do
    'buf_size': 'Py_default_vector_length',
    'win_s': 'Py_default_vector_length',
    'size': 'Py_default_vector_length',
    # and here too
    'hop_size': 'Py_default_vector_length / 2',
    'hop_s': 'Py_default_vector_length / 2',
    # these should be alright
    'samplerate': 'Py_aubio_default_samplerate',
    # now for the non obvious ones
    'n_filters': '40',
    'n_coeffs': '13',
    'n_channels': '40',
    'nelems': '10',
    'flow': '0.',
    'fhig': '1.',
    'ilow': '0.',
    'ihig': '1.',
    'thrs': '0.5',
    'ratio': '0.5',
    'method': '"default"',
    'uri': '"none"',
    'transpose': '0.',
    }

member_types = {
        'name': 'type',
        'char_t*': 'T_STRING',
        'uint_t': 'T_INT',
        'smpl_t': 'AUBIO_NPY_SMPL',
        }

pyfromtype_fn = {
        'smpl_t': 'PyFloat_FromDouble',
        'uint_t': 'PyLong_FromUnsignedLong',
        'sint_t': 'PyLong_FromLong',
        'fvec_t*': 'PyAubio_CFvecToArray',
        'fmat_t*': 'PyAubio_CFmatToArray',
        'char_t*': 'PyUnicode_FromString',
        }

# The help of getters, by class and name
objgetterdocs = {
        'pitch': {
            'get_unit': "get_unit()\\n\\nThe unit of set_unit(): `Hz`, `midi`, "
                "`cent` or `bin`.",
            },
        'tempo': {
            'get_tatum_signature': "get_tatum_signature()\\n\\nHow many "
                "tatums a beat has, as set_tatum_signature() sets it.",
            },
        }

# inputs whose arrays are held during the call; fvec inputs use pytoaubio_in_fn
pytoaubio_fn = {
        'cvec_t*': 'PyAubio_PyCvecToCCvec',
        #'fmat_t*': 'PyAubio_ArrayToCFmat',
        }

# read-only inputs: copied when strided, the copy is released after the call
pytoaubio_in_fn = {
        'fvec_t*': 'PyAubio_ArrayToCFvecIn',
        }

newfromtype_fn = {
        'fvec_t*': 'new_py_fvec',
        'fmat_t*': 'new_py_fmat',
        'cvec_t*': 'new_py_cvec',
        }

delfromtype_fn = {
        'fvec_t*': 'Py_DECREF',
        'fmat_t*': 'Py_DECREF',
        'cvec_t*': 'Py_DECREF',
        }

param_init = {
        'char_t*': 'NULL',
        'uint_t': '0',
        'sint_t': 0,
        'smpl_t': 0.,
        'lsmp_t': 0.,
        }

pyargparse_chars = {
        'smpl_t': 'f', # if not usedouble else 'd',
        'uint_t': 'i',
        'sint_t': 'i',
        'char_t*': 's',
        'fmat_t*': 'O',
        'fvec_t*': 'O',
        'cvec_t*': 'O',
        }

objoutsize = {
        'onset': '1',
        'pitch': '1',
        'notes': '3',
        'mfcc': 'self->n_coeffs',
        'specdesc': '1',
        'tempo': '1',
        'filterbank': 'self->n_filters',
        'tss': 'self->buf_size',
        'dct': 'self->size',
        'pcen': 'self->n_channels',
        'drums': '6',
        'chroma': '12',
        }

# Typed getters of the last call's output, so that a caller needs no index
# into the array a call returns: (method, index, 'bool' or 'float', doc).
# Each reads one value of that array: no array is made, nothing is copied.
# A new getter needs a line in python/lib/aubio/_aubio.pyi too (stubtest).
objoutputgetters = {
        'tempo': [
            ('is_beat', 0, 'bool',
                "is_beat()\\n\\nWhether the last call found a beat in its hop: "
                "its output[0] is not 0. get_last() gives the beat's time."),
            ],
        'onset': [
            ('is_onset', 0, 'bool',
                "is_onset()\\n\\nWhether the last call found an onset in its "
                "hop: its output[0] is not 0. get_last() gives the onset's "
                "time."),
            ],
        'pitch': [
            ('get_pitch', 0, 'float',
                "get_pitch()\\n\\nThe pitch the last call found, in the unit "
                "of set_unit() (0 when none): its output[0]."),
            ],
        'specdesc': [
            ('get_descriptor', 0, 'float',
                "get_descriptor()\\n\\nThe spectral descriptor of the last "
                "call: its output[0]."),
            ],
        'notes': [
            ('get_note_on', 0, 'float',
                "get_note_on()\\n\\nThe MIDI note the last call started, or 0 "
                "for none: its output[0]."),
            ('get_velocity', 1, 'float',
                "get_velocity()\\n\\nThe velocity of the note the last call "
                "started (1 to 127), or 0 for none: its output[1]."),
            ('get_note_off', 2, 'float',
                "get_note_off()\\n\\nThe MIDI note the last call ended, or 0 "
                "for none: its output[2]."),
            ],
        }

objinputsize = {
        'mfcc': 'self->buf_size / 2 + 1',
        'notes': 'self->hop_size',
        'onset': 'self->hop_size',
        'pitch': 'self->hop_size',
        'specdesc': 'self->buf_size / 2 + 1',
        'tempo': 'self->hop_size',
        'tss': 'self->buf_size / 2 + 1',
        'pcen': 'self->n_channels',
        'drums': 'self->buf_size / 2 + 1',
        'chroma': 'self->buf_size / 2 + 1',
        }

def get_name(proto):
    name = proto.removeprefix('const ').replace(' *', '* ').split()[1].split('(')[0]
    name = name.replace('*','')
    if name == '': raise ValueError(proto + "gave empty name")
    return name

def get_return_type(proto):
    import re
    paramregex = re.compile(r'(\w+ ?\*?).*')
    outputs = paramregex.findall(proto.removeprefix('const '))
    assert len(outputs) == 1
    return outputs[0].replace(' ', '')

def split_type(arg):
    """ arg = 'foo *name'
        return ['foo*', 'name'] """
    l = arg.split()
    type_arg = {} #'type': l[0], 'name': l[1]}
    type_arg['type'] = " ".join(l[:-1])
    type_arg['name'] = l[-1]
    # fix up type / name
    if type_arg['name'].startswith('*'):
        # ['foo', '*name'] -> ['foo*', 'name']
        type_arg['type'] += '*'
        type_arg['name'] = type_arg['name'][1:]
    if type_arg['type'].endswith(' *'):
        # ['foo *', 'name'] -> ['foo*', 'name']
        type_arg['type'] = type_arg['type'].replace(' *','*')
    if type_arg['type'].startswith('const '):
        # ['foo *', 'name'] -> ['foo*', 'name']
        type_arg['type'] = type_arg['type'].replace('const ','')
    return type_arg

def get_params(proto):
    """ get the list of parameters from a function prototype
    example: proto = "int main (int argc, char ** argv)"
    returns: ['int argc', 'char ** argv']
    """
    import re
    paramregex = re.compile(r'.*\((.*)\);')
    a = paramregex.findall(proto)[0].split(', ')
    #a = [i.replace('const ', '') for i in a]
    return a

def get_input_params(proto):
    a = get_params(proto)
    return [i.replace('const ', '') for i in a if (i.startswith('const ') or i.startswith('uint_t ') or i.startswith('smpl_t '))]

def get_output_params(proto):
    a = get_params(proto)
    return [i for i in a if not i.startswith('const ')][1:]

def get_params_types_names(proto):
    """ get the list of parameters from a function prototype
    example: proto = "int main (int argc, char ** argv)"
    returns: [['int', 'argc'], ['char **','argv']]
    """
    a = list(map(split_type, get_params(proto)))
    #print proto, a
    #import sys; sys.exit(1)
    return a

class MappedObject(object):

    def __init__(self, prototypes, usedouble = False):
        if usedouble:
            pyargparse_chars['smpl_t'] = 'd'
        self.prototypes = prototypes

        self.shortname = prototypes['shortname']
        self.longname = prototypes['longname']
        self.new_proto = prototypes['new'][0]
        self.del_proto = prototypes['del'][0]
        self.do_proto = prototypes['do'][0]
        self.input_params = get_params_types_names(self.new_proto)
        # a pointer member reads the same however the header spaces its "*"
        self.input_params_list = "; ".join(
            re.sub(r' *\* *', ' *  ', p) for p in get_input_params(self.new_proto))
        self.outputs = get_params_types_names(self.do_proto)[2:]
        self.do_inputs = [get_params_types_names(self.do_proto)[1]]
        self.do_outputs = get_params_types_names(self.do_proto)[2:]
        # the array a call returns, read by the objoutputgetters
        self.call_output = self.do_outputs[0]['name']
        struct_output_str = ["PyObject *{0[name]}".format(i) for i in self.do_outputs]
        if len(self.prototypes['rdo']):
            rdo_outputs = get_params_types_names(prototypes['rdo'][0])[2:]
            struct_output_str += ["PyObject *{0[name]}".format(i) for i in rdo_outputs]
            self.outputs += rdo_outputs
        self.struct_outputs = ";\n    ".join(struct_output_str)

        #print ("input_params: ", map(split_type, get_input_params(self.do_proto)))
        #print ("output_params", map(split_type, get_output_params(self.do_proto)))

    def gen_code(self):
        out = ""
        try:
            out += self.gen_struct()
            out += self.gen_doc()
            out += self.gen_new()
            out += self.gen_init()
            out += self.gen_del()
            out += self.gen_do()
            if len(self.prototypes['rdo']):
                self.do_proto = self.prototypes['rdo'][0]
                self.do_inputs = [get_params_types_names(self.do_proto)[1]]
                self.do_outputs = get_params_types_names(self.do_proto)[2:]
                out += self.gen_do(method='rdo')
            out += self.gen_memberdef()
            out += self.gen_set()
            out += self.gen_get()
            out += self.gen_output_getters()
            out += self.gen_locked()
            out += self.gen_methodef()
            out += self.gen_typeobject()
        except Exception as e:
            print ("Failed generating code for", self.shortname)
            raise
        return out

    def gen_struct(self):
        out = """
// {shortname} structure
typedef struct{{
    PyObject_HEAD
    // pointer to aubio object
    {longname} *o;
    // input parameters
    {input_params_list};
    // output results
    {struct_outputs};
}} Py_{shortname};
"""
        return out.format(**self.__dict__)

    def gen_doc(self):
        sig = []
        for p in self.input_params:
            name = p['name']
            defval = aubiodefvalue[name].replace('"','\\\"')
            sig.append("{name}={defval}".format(defval=defval, name=name))
        out = """
#ifndef PYAUBIO_{shortname}_doc
#define PYAUBIO_{shortname}_doc "{shortname}({sig})"
#endif /* PYAUBIO_{shortname}_doc */

static char Py_{shortname}_doc[] = ""
PYAUBIO_{shortname}_doc
"";
"""
        return out.format(sig=', '.join(sig), **self.__dict__)

    def gen_new(self):
        out = """
// new {shortname}
static PyObject *
Py_{shortname}_new (PyTypeObject * pytype, PyObject * args, PyObject * kwds)
{{
    Py_{shortname} *self;
""".format(**self.__dict__)
        params = self.input_params
        # uint_t arguments are parsed signed, so that a negative value is
        # refused instead of wrapping around ("I" does no range check)
        for p in params:
            out += """
    {0} {1} = {2};""".format('sint_t' if p['type'] == 'uint_t' else p['type'],
                p['name'], param_init[p['type']])
        plist = ", ".join(["\"%s\"" % p['name'] for p in params])
        out += """
    static char *kwlist[] = {{ {plist}, NULL }};""".format(plist = plist)
        argchars = "".join([pyargparse_chars[p['type']] for p in params])
        arglist = ", ".join(["&%s" % p['name'] for p in params])
        out += """
    if (!PyArg_ParseTupleAndKeywords (args, kwds, "|{argchars}", kwlist,
              {arglist})) {{
        return NULL;
    }}
""".format(argchars = argchars, arglist = arglist)
        out += """
    self = (Py_{shortname} *) pytype->tp_alloc (pytype, 0);
    if (self == NULL) {{
        return NULL;
    }}
""".format(**self.__dict__)
        params = self.input_params
        for p in params:
            out += self.check_valid(p)
        out += """
    return (PyObject *)self;
}
"""
        return out

    # every error after tp_alloc releases self: the dealloc copes with the
    # members that are still NULL
    new_error_return = """Py_DECREF (self);
        return NULL;"""

    def check_valid(self, p):
        if p['type'] == 'uint_t':
            return self.check_valid_uint(p)
        if p['type'] == 'char_t*':
            return self.check_valid_char(p)
        if p['type'] == 'smpl_t':
            return self.check_valid_smpl(p)
        else:
            print ("ERROR, no idea how to check %s for validity" % p['type'])

    def check_valid_uint(self, p):
        name = p['name']
        return """
    self->{name} = {defval};
    if ({name} > 0) {{
        self->{name} = {name};
    }} else if ({name} < 0) {{
        PyErr_SetString (PyExc_ValueError, "can not use negative value for {name}");
        {error_return}
    }}
""".format(defval = aubiodefvalue[name], name = name,
        error_return = self.new_error_return)

    def check_valid_char(self, p):
        name = p['name']
        # keep a copy: the parsed char* belongs to the argument, a Python str
        # that can be freed while this object still reads self->{name}
        return """
    self->{name} = PyAubio_StrDup ({name} != NULL ? {name} : {defval});
    if (self->{name} == NULL) {{
        {error_return}
    }}
""".format(defval = aubiodefvalue[name], name = name,
        error_return = self.new_error_return)

    def check_valid_smpl(self, p):
        name = p['name']
        return """
    self->{name} = {defval};
    if ({name} != 0.) {{
        self->{name} = {name};
    }}
""".format(defval = aubiodefvalue[name], name = name)

    def gen_init(self):
        out = """
// init {shortname}
static int
Py_{shortname}_init (Py_{shortname} * self, PyObject * Py_UNUSED(args),
    PyObject * Py_UNUSED(kwds))
{{
""".format(**self.__dict__)
        out += """
  {longname} *o;""".format(**self.__dict__)
        for o in self.outputs:
            out += """
  PyObject *{name};""".format(name = o['name'])
        new_name = get_name(self.new_proto)
        new_params = ", ".join(["self->%s" % s['name'] for s in self.input_params])
        out += """
  o = {new_name}({new_params});
""".format(new_name = new_name, new_params = new_params)
        paramchars = "%s"
        paramvals = "self->method"
        out += """
  // return -1 and set error string on failure
  if (o == NULL) {{
    if (PyErr_Occurred() == NULL)
      PyErr_Format (PyExc_RuntimeError, "failed creating {shortname}");
    return -1;
  }}
""".format(paramchars = paramchars, paramvals = paramvals, **self.__dict__)
        out += """
  // a warning turned into an exception
  if (PyErr_Occurred()) {{
    {del_fn}(o);
    return -1;
  }}
""".format(del_fn = get_name(self.del_proto))
        output_create = ""
        for o in self.outputs:
            output_create += """
  {name} = {create_fn}({output_size});""".format(name = o['name'],
                create_fn = newfromtype_fn[o['type']],
                output_size = objoutsize[self.shortname])
        missing = " || ".join(["%s == NULL" % o['name'] for o in self.outputs])
        release = "".join(["""
    Py_XDECREF({name});""".format(name = o['name']) for o in self.outputs])
        assign = "".join(["""
  self->{name} = {name};""".format(name = o['name']) for o in self.outputs])
        out += """
  // TODO get internal params after actual object creation?

  // create outputs. The object is set last: numpy can detach while it
  // allocates them, and other calls must find it complete or not at all{output_create}
  if ({missing}) {{{release}
    {del_fn}(o);
    return -1;
  }}{assign}
  self->o = o;

  return 0;
}}
""".format(output_create = output_create, missing = missing,
        release = release, assign = assign, del_fn = get_name(self.del_proto))
        return out

    def gen_memberdef(self):
        out = """
static PyMemberDef Py_{shortname}_members[] = {{
""".format(**self.__dict__)
        for p in get_params_types_names(self.new_proto):
            tmp = "  {{\"{name}\", {ttype}, offsetof (Py_{shortname}, {name}), READONLY, \"TODO documentation\"}},\n"
            pytype = member_types[p['type']]
            out += tmp.format(name = p['name'], ttype = pytype, shortname = self.shortname)
        out += """  {0}, // sentinel
};
"""
        return out

    def gen_del(self):
        out = """
// del {shortname}
static void
Py_{shortname}_del  (Py_{shortname} * self)
{{""".format(**self.__dict__)
        for o in self.outputs:
            name = o['name']
            del_out = delfromtype_fn[o['type']]
            out += """
  if (self->{name}) {{
    {del_out}(self->{name});
  }}""".format(del_out = del_out, name = name)
        for p in self.input_params:
            if p['type'] == 'char_t*':
                out += """
  PyMem_Free(self->{name});""".format(name = p['name'])
        del_fn = get_name(self.del_proto)
        out += """
  if (self->o) {{
    {del_fn}(self->o);
  }}
  Py_TYPE(self)->tp_free((PyObject *) self);
}}
""".format(del_fn = del_fn)
        return out

    def gen_do(self, method = 'do'):
        # 'do' is the type's tp_call (a ternaryfunc), 'rdo' a METH_VARARGS
        # method: each must have its slot's exact parameter list
        kwds = ", PyObject * Py_UNUSED(kwds)" if method == 'do' else ""
        out = """
// do {shortname}
static PyObject*
Pyaubio_{shortname}_{method}  (Py_{shortname} * self, PyObject * args{kwds})
{{""".format(method = method, kwds = kwds, **self.__dict__)
        input_params = self.do_inputs
        output_params = self.do_outputs
        #print input_params
        #print output_params
        out += """
    PyObject *outputs;"""
        # the C views of the arrays and the references that keep them alive
        # are locals: another thread's call can start before this one ends
        releases = []
        for input_param in input_params:
            name = input_param['name']
            out += """
    PyObject *py_{0};
    {1} {0};""".format(name, input_param['type'][:-1])
            if input_param['type'] in pytoaubio_in_fn:
                out += """
    PyObject *own_{0} = NULL;""".format(name)
                releases.append("Py_XDECREF(own_%s);" % name)
        for p in input_params + output_params:
            if p in output_params:
                out += """
    {1} c_{0};""".format(p['name'], p['type'][:-1])
            if p['type'] == 'cvec_t*':
                out += """
    PyAubio_CvecArrays arrays_{0} = {{NULL, NULL}};""".format(p['name'])
                releases.append("PyAubio_ReleaseCvec (&arrays_%s);" % p['name'])
        # error paths are inside an if block, the final release is not
        release = "".join("""
        %s""" % r for r in releases)
        release_done = "".join("""
    %s""" % r for r in releases)
        refs = ", ".join(["&py_%s" % p['name'] for p in input_params])
        pyparamtypes = "".join([pyargparse_chars[p['type']] for p in input_params])
        out += """
    if (!PyAubio_IsInitialised ((PyObject *)self, self->o)) {{
        return NULL;
    }}
    if (!PyArg_ParseTuple (args, "{pyparamtypes}", {refs})) {{
        return NULL;
    }}""".format(refs = refs, pyparamtypes = pyparamtypes, **self.__dict__)
        for input_param in input_params:
            if input_param['type'] in pytoaubio_in_fn:
                out += """

    if (!{pytoaubio}(py_{0[name]}, &{0[name]}, &own_{0[name]})) {{{release}
        return NULL;
    }}""".format(input_param, release = release,
                pytoaubio = pytoaubio_in_fn[input_param['type']])
            else:
                out += """

    if (!{pytoaubio}(py_{0[name]}, &{0[name]}, &arrays_{0[name]})) {{{release}
        return NULL;
    }}""".format(input_param, release = release,
                pytoaubio = pytoaubio_fn[input_param['type']])
        if self.shortname in objinputsize:
            out += """

    if ({0[name]}.length != {expected_size}) {{
        PyErr_Format (PyExc_ValueError,
            "input size of {shortname} should be %d, not %d",
            {expected_size}, {0[name]}.length);{release}
        return NULL;
    }}""".format(input_param, expected_size = objinputsize[self.shortname],
            release = release, **self.__dict__)
        else:
            out += """

    // TODO: check input sizes"""
        for output_param in output_params:
            if output_param['type'] == 'fvec_t*':
                # the object's own array: it must keep the length of gen_init
                convert = "PyAubio_OutputToCFvec"
                args = "%s, &c_%s" % (objoutsize[self.shortname],
                        output_param['name'])
            else:
                convert = "PyAubio_OutputToCCvec"
                args = "&c_{0}, &arrays_{0}".format(output_param['name'])
            out += """

    if (!{convert}(self->{name}, {args})) {{{release}
        return NULL;
    }}""".format(convert = convert, name = output_param['name'], args = args,
            release = release)
        do_fn = get_name(self.do_proto)
        inputs = ", ".join(['&'+p['name'] for p in input_params])
        c_outputs = ", ".join(["&c_%s" % p['name'] for p in self.do_outputs])
        outputs = ", ".join(["self->%s" % p['name'] for p in self.do_outputs])
        out += """

    {do_fn}(self->o, {inputs}, {c_outputs});{release}

    // an error logged by aubio is a Python exception: raise it
    if (PyErr_Occurred() != NULL) {{
        return NULL;
    }}
""".format(
        do_fn = do_fn, release = release_done,
        inputs = inputs, c_outputs = c_outputs,
        )
        if len(self.do_outputs) > 1:
            out += """
    outputs = PyTuple_New({:d});
    if (outputs == NULL) {{
        return NULL;
    }}""".format(len(self.do_outputs))
            for i, p in enumerate(self.do_outputs):
                out += """
    Py_INCREF(self->{p[name]});
    PyTuple_SetItem( outputs, {i}, self->{p[name]});""".format(i = i, p = p)
        else:
            out += """
    Py_INCREF(self->{p[name]});
    outputs = self->{p[name]};""".format(p = self.do_outputs[0])
        out += """

    return outputs;
}}
""".format(
        outputs = outputs,
        )
        return out

    def gen_set(self):
        out = """
// {shortname} setters
""".format(**self.__dict__)
        for set_param in self.prototypes['set']:
            params = get_params_types_names(set_param)[1:]
            param = self.shortname.split('_set_')[-1]
            # uint_t arguments are parsed signed, as in gen_new
            paramdecls = "".join(["""
   {0} {1};""".format('sint_t' if p['type'] == 'uint_t' else p['type'],
                p['name']) for p in params])
            method_name = get_name(set_param)
            param = method_name.split('aubio_'+self.shortname+'_set_')[-1]
            refs = ", ".join(["&%s" % p['name'] for p in params])
            paramlist = ", ".join([("(uint_t)%s" if p['type'] == 'uint_t'
                else "%s") % p['name'] for p in params])
            if len(params):
                paramlist = "," + paramlist
            pyparamtypes = ''.join([pyargparse_chars[p['type']]
                for p in params])
            check_negative = "".join(["""
  if ({name} < 0) {{
    PyErr_SetString (PyExc_ValueError,
        "{method}: can not use negative value for {name}");
    return NULL;
  }}""".format(name = p['name'], method = get_name(set_param).replace(
                'aubio_' + self.shortname + '_', self.shortname + '.'))
                for p in params if p['type'] == 'uint_t'])
            args = "args" if len(refs) and len(pyparamtypes) else "Py_UNUSED(args)"
            out += """
static PyObject *
Pyaubio_{shortname}_set_{param} (Py_{shortname} *self, PyObject *{args})
{{
  uint_t err = 0;
  {paramdecls}

  if (!PyAubio_IsInitialised ((PyObject *)self, self->o)) {{
    return NULL;
  }}
""".format(param = param, paramdecls = paramdecls, args = args, **self.__dict__)

            if len(refs) and len(pyparamtypes):
                out += """

  if (!PyArg_ParseTuple (args, "{pyparamtypes}", {refs})) {{
    return NULL;
  }}{check_negative}
""".format(pyparamtypes = pyparamtypes, refs = refs,
        check_negative = check_negative)

            out += """
  err = aubio_{shortname}_set_{param} (self->o {paramlist});

  if (err > 0 || PyErr_Occurred() != NULL) {{
    if (PyErr_Occurred() == NULL) {{
      PyErr_SetString (PyExc_ValueError, "error running aubio_{shortname}_set_{param}");
    }} else {{
      // change the RuntimeError into ValueError
      PyObject *type, *value, *traceback;
      PyErr_Fetch(&type, &value, &traceback);
      Py_XDECREF(type);
      type = PyExc_ValueError;
      Py_XINCREF(type);
      PyErr_Restore(type, value, traceback);
    }}
    return NULL;
  }}
  Py_RETURN_NONE;
}}
""".format(param = param, refs = refs, paramdecls = paramdecls,
        pyparamtypes = pyparamtypes, paramlist = paramlist, **self.__dict__)
        return out

    def gen_get(self):
        out = """
// {shortname} getters
""".format(**self.__dict__)
        for method in self.prototypes['get']:
            params = get_params_types_names(method)
            method_name = get_name(method)
            assert len(params) == 1, \
                "get method has more than one parameter %s" % params
            param = method_name.split('aubio_'+self.shortname+'_get_')[-1]
            paramtype = get_return_type(method)
            ptypeconv = pyfromtype_fn[paramtype]
            if method.startswith('const '):
                paramtype = 'const ' + paramtype
            out += """
static PyObject *
Pyaubio_{shortname}_get_{param} (Py_{shortname} *self, PyObject *Py_UNUSED(unused))
{{
  {ptype} {param};
  if (!PyAubio_IsInitialised ((PyObject *)self, self->o)) {{
    return NULL;
  }}
  {param} = aubio_{shortname}_get_{param} (self->o);
  return (PyObject *){ptypeconv} ({param});
}}
""".format(param = param, ptype = paramtype, ptypeconv = ptypeconv,
        **self.__dict__)
        return out

    def gen_output_getters(self):
        out = ""
        for name, index, kind, _ in objoutputgetters.get(self.shortname, []):
            if kind == 'bool':
                ret = "PyBool_FromLong (value != 0.)"
            else:
                ret = "PyFloat_FromDouble (value)"
            out += """
static PyObject *
Pyaubio_{shortname}_{name} (Py_{shortname} *self, PyObject *Py_UNUSED(unused))
{{
  double value;
  if (!PyAubio_IsInitialised ((PyObject *)self, self->o)
      || !PyAubio_OutputValue (self->{output}, {index}, &value)) {{
    return NULL;
  }}
  return {ret};
}}
""".format(name = name, ret = ret, output = self.call_output, index = index,
        **self.__dict__)
        return out

    def gen_locked(self):
        # the wrappers that lock the object on free-threaded Python: see
        # PYAUBIO_LOCKED in aubio-types.h
        setters = ["Py" + get_name(m) for m in self.prototypes['set']]
        methods = ["Py" + get_name(m) for kind in ('get', 'rdo')
                for m in self.prototypes[kind]]
        methods += ["Pyaubio_%s_%s" % (self.shortname, getter[0])
                for getter in objoutputgetters.get(self.shortname, [])]
        out = "".join("""
PYAUBIO_LOCKED_SETTER (Py_{0}, {1})""".format(self.shortname, m)
                for m in setters)
        out += "".join("""
PYAUBIO_LOCKED_METHOD (Py_{0}, {1})""".format(self.shortname, m)
                for m in methods)
        return out + """
PYAUBIO_LOCKED_CALL (Py_{0}, Pyaubio_{0}_do)
PYAUBIO_LOCKED_INIT (Py_{0}, Py_{0}_init)
""".format(self.shortname)

    def gen_methodef(self):
        out = """
static PyMethodDef Py_{shortname}_methods[] = {{""".format(**self.__dict__)
        for m in self.prototypes['set']:
            name = get_name(m)
            shortname = name.replace('aubio_%s_' % self.shortname, '')
            out += """
  {{"{shortname}", (PyCFunction) PYAUBIO_LOCKED (Py{name}),
    METH_VARARGS, ""}},""".format(name = name, shortname = shortname)
        for m in self.prototypes['get']:
            name = get_name(m)
            shortname = name.replace('aubio_%s_' % self.shortname, '')
            doc = objgetterdocs.get(self.shortname, {}).get(shortname, '')
            out += """
  {{"{shortname}", (PyCFunction) PYAUBIO_LOCKED (Py{name}),
    METH_NOARGS, "{doc}"}},""".format(name = name, shortname = shortname,
                    doc = doc)
        for m in self.prototypes['rdo']:
            name = get_name(m)
            shortname = name.replace('aubio_%s_' % self.shortname, '')
            out += """
  {{"{shortname}", (PyCFunction) PYAUBIO_LOCKED (Py{name}),
    METH_VARARGS, ""}},""".format(name = name, shortname = shortname)
        for name, _, _, doc in objoutputgetters.get(self.shortname, []):
            out += """
  {{"{name}", (PyCFunction) PYAUBIO_LOCKED (Pyaubio_{shortname}_{name}),
    METH_NOARGS, "{doc}"}},""".format(name = name, doc = doc,
                    shortname = self.shortname)
        out += """
  {0} /* sentinel */
};
"""
        return out

    def gen_typeobject(self):
        return """
PyTypeObject Py_{shortname}Type = {{
  PyVarObject_HEAD_INIT (NULL, 0)
  .tp_name = "aubio.{shortname}",
  .tp_basicsize = sizeof (Py_{shortname}),
  .tp_dealloc = (destructor) Py_{shortname}_del,
  .tp_call = (ternaryfunc) PYAUBIO_LOCKED (Pyaubio_{shortname}_do),
  .tp_flags = Py_TPFLAGS_DEFAULT,
  .tp_doc = Py_{shortname}_doc,
  .tp_methods = Py_{shortname}_methods,
  .tp_members = Py_{shortname}_members,
  .tp_init = (initproc) PYAUBIO_LOCKED (Py_{shortname}_init),
  .tp_new = Py_{shortname}_new,
}};
""".format(**self.__dict__)
