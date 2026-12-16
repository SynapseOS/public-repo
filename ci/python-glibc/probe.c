// Минимальное расширение для проверки ABI CPython 3.13
#define PY_SSIZE_T_CLEAN
#include <Python.h>
#if PY_MAJOR_VERSION != 3 || PY_MINOR_VERSION != 13
#error "CPython 3.13 headers required"
#endif
static PyObject *answer(PyObject *self, PyObject *args)
{
    return PyLong_FromLong(42);
}
static PyMethodDef methods[] = {
    {"answer", answer, METH_NOARGS, "Return the ABI probe value."},
    {NULL, NULL, 0, NULL}
};
static struct PyModuleDef module = {
    PyModuleDef_HEAD_INIT, "_synprobe", NULL, -1, methods
};
PyMODINIT_FUNC PyInit__synprobe(void)
{
    return PyModule_Create(&module);
}
