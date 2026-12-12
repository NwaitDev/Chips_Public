import java.io.File;
import java.util.ArrayDeque;
import java.util.ArrayList;
import java.util.Collections;
import java.util.Deque;
import java.util.HashMap;
import java.util.HashSet;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;
import java.util.Set;

import org.eclipse.emf.common.util.EList;
import org.eclipse.emf.common.util.TreeIterator;
import org.eclipse.emf.common.util.URI;
import org.eclipse.emf.ecore.EObject;
import org.eclipse.emf.ecore.EPackage;
import org.eclipse.emf.ecore.EReference;
import org.eclipse.emf.ecore.EStructuralFeature;
import org.eclipse.emf.ecore.resource.Resource;
import org.eclipse.emf.ecore.resource.ResourceSet;
import org.eclipse.emf.ecore.resource.impl.ResourceSetImpl;
import org.eclipse.emf.ecore.xmi.impl.EcoreResourceFactoryImpl;
import org.eclipse.emf.ecore.xmi.impl.XMIResourceFactoryImpl;
import org.eclipse.emf.ecore.util.EcoreUtil;

public class BipPrune {

    static final String[] PRUNABLE = {
        "atomTypes", "compoundTypes", "connectorTypes", "portTypes", "dataTypes", "constData", "prototypes"
    };

    static String metamodelPath;
    static String inputPath;
    static String outputPath;
    static String rootName = "SYSTEM_COMPOUND";
    static boolean prunePrototypes = false;
    static boolean verbose = false;

    private static URI fileUri(String path) {
        return URI.createFileURI(new File(path).getAbsolutePath());
    }

    private static void registerPackage(ResourceSet rs, EPackage pkg) {
        rs.getPackageRegistry().put(pkg.getNsURI(), pkg);
        for (EPackage sub : pkg.getESubpackages()) {
            registerPackage(rs, sub);
        }
    }

    private static void usage() {
        System.err.println("usage: ./bipprune.sh [-r <root compound>] [-p] [-v] <bip metamodel> <input model> <output model>");
        System.err.println();
        System.err.println("  -r  name of the root compound type (default: SYSTEM_COMPOUND)");
        System.err.println("  -p  also remove the function prototypes that are never called from the root");
        System.err.println("  -v  list the removed elements");
    }

    private static boolean parseArgs(String[] args) {
        List<String> positional = new ArrayList<>();
        for (int i = 0; i < args.length; i++) {
            String arg = args[i];
            if (arg.equals("-r")) {
                if (i + 1 >= args.length) {
                    System.err.println("error, -r expects a compound type name...");
                    return false;
                }
                rootName = args[++i];
            } else if (arg.equals("-p")) {
                prunePrototypes = true;
            } else if (arg.equals("-v")) {
                verbose = true;
            } else if (arg.startsWith("-")) {
                System.err.println("error, unknown option " + arg + "...");
                return false;
            } else {
                positional.add(arg);
            }
        }
        if (positional.size() != 3) {
            System.err.println("error, wrong number of arguments...");
            return false;
        }
        metamodelPath = positional.get(0);
        inputPath = positional.get(1);
        outputPath = positional.get(2);
        if (!metamodelPath.endsWith(".ecore")) {
            System.err.println("error, metamodel must be a .ecore file...");
            return false;
        }
        if (!inputPath.endsWith(".xmi") || !outputPath.endsWith(".xmi")) {
            System.err.println("error, input and output models must be .xmi files...");
            return false;
        }
        return true;
    }

    private static EObject topLevel(EObject obj, EObject pkg) {
        EObject current = obj;
        while (current != null && current.eContainer() != pkg) {
            current = current.eContainer();
        }
        return current;
    }

    private static List<EObject> referencedBy(EObject obj) {
        List<EObject> result = new ArrayList<>();
        for (EReference ref : obj.eClass().getEAllReferences()) {
            if (ref.isContainment() || ref.isContainer() || ref.isDerived() || !obj.eIsSet(ref)) {
                continue;
            }
            Object value = obj.eGet(ref, true);
            if (ref.isMany()) {
                for (Object o : (List<?>) value) {
                    if (o instanceof EObject) {
                        result.add((EObject) o);
                    }
                }
            } else if (value instanceof EObject) {
                result.add((EObject) value);
            }
        }
        return result;
    }

    private static String functionName(EObject obj) {
        EStructuralFeature feature = obj.eClass().getEStructuralFeature("functionName");
        if (feature == null || feature.isMany()) {
            return null;
        }
        Object value = obj.eGet(feature);
        return value == null ? null : value.toString();
    }

    private static String label(EObject obj) {
        EStructuralFeature nameFeature = obj.eClass().getEStructuralFeature("name");
        if (nameFeature != null && obj.eGet(nameFeature) != null) {
            return obj.eGet(nameFeature).toString();
        }
        EStructuralFeature fnameFeature = obj.eClass().getEStructuralFeature("functionName");
        if (fnameFeature != null && obj.eGet(fnameFeature) != null) {
            return obj.eGet(fnameFeature).toString();
        }
        return obj.eClass().getName();
    }

    @SuppressWarnings("unchecked")
    private static EList<EObject> featureList(EObject pkg, String featureName) {
        EStructuralFeature feature = pkg.eClass().getEStructuralFeature(featureName);
        if (feature == null) {
            return null;
        }
        return (EList<EObject>) pkg.eGet(feature);
    }

    private static List<EObject> keptObjects(EObject pkg, Set<EObject> candidates, Set<EObject> kept) {
        List<EObject> result = new ArrayList<>();
        result.add(pkg);
        TreeIterator<EObject> it = pkg.eAllContents();
        while (it.hasNext()) {
            EObject obj = it.next();
            if (candidates.contains(obj) && !kept.contains(obj)) {
                it.prune();
                continue;
            }
            result.add(obj);
        }
        return result;
    }

    @SuppressWarnings("unchecked")
    private static boolean repointReferences(EObject pkg, Set<EObject> candidates, Set<EObject> kept) {
        List<EObject> objects = keptObjects(pkg, candidates, kept);
        Map<String, EObject> byId = new HashMap<>();
        for (EObject obj : objects) {
            String id = EcoreUtil.getID(obj);
            if (id != null) {
                byId.putIfAbsent(id, obj);
            }
        }
        boolean ok = true;
        int repointed = 0;
        for (EObject obj : objects) {
            for (EReference ref : obj.eClass().getEAllReferences()) {
                if (ref.isContainment() || ref.isContainer() || ref.isDerived() || !ref.isChangeable() || !obj.eIsSet(ref)) {
                    continue;
                }
                Object value = obj.eGet(ref, true);
                List<Object> targets = ref.isMany() ? new ArrayList<>((List<Object>) value) : Collections.singletonList(value);
                List<Object> fixed = new ArrayList<>();
                boolean changed = false;
                for (Object t : targets) {
                    if (t instanceof EObject && isRemoved((EObject) t, pkg, candidates, kept)) {
                        String id = EcoreUtil.getID((EObject) t);
                        EObject replacement = id == null ? null : byId.get(id);
                        if (replacement == null) {
                            System.err.println("error, " + label(obj) + "." + ref.getName() + " references " + label((EObject) t) + " which is removed...");
                            ok = false;
                            fixed.add(t);
                        } else {
                            fixed.add(replacement);
                            changed = true;
                            repointed++;
                        }
                    } else {
                        fixed.add(t);
                    }
                }
                if (changed) {
                    obj.eSet(ref, ref.isMany() ? fixed : fixed.get(0));
                }
            }
        }
        if (verbose && repointed > 0) {
            System.out.println("  repointed " + repointed + " name-based reference(s) away from removed elements");
        }
        return ok;
    }

    private static boolean isRemoved(EObject obj, EObject pkg, Set<EObject> candidates, Set<EObject> kept) {
        EObject top = topLevel(obj, pkg);
        return top != null && candidates.contains(top) && !kept.contains(top);
    }

    private static boolean prune(EObject pkg) {
        Set<EObject> candidates = new HashSet<>();
        for (String featureName : PRUNABLE) {
            EList<EObject> list = featureList(pkg, featureName);
            if (list != null) {
                candidates.addAll(list);
            }
        }

        EObject root = null;
        EList<EObject> compounds = featureList(pkg, "compoundTypes");
        if (compounds != null) {
            for (EObject ct : compounds) {
                if (rootName.equals(label(ct))) {
                    root = ct;
                }
            }
        }
        if (root == null) {
            System.err.println("error, no compound type named " + rootName + " in package " + label(pkg) + "...");
            return false;
        }

        Set<EObject> kept = new HashSet<>();
        Deque<EObject> worklist = new ArrayDeque<>();
        kept.add(root);
        worklist.add(root);
        Map<String, List<EObject>> prototypesByName = new HashMap<>();
        EList<EObject> prototypes = featureList(pkg, "prototypes");
        if (prototypes != null) {
            for (EObject proto : prototypes) {
                String fname = functionName(proto);
                if (prunePrototypes && fname != null) {
                    prototypesByName.computeIfAbsent(fname, k -> new ArrayList<>()).add(proto);
                } else if (kept.add(proto)) {
                    worklist.add(proto);
                }
            }
        }

        while (!worklist.isEmpty()) {
            EObject element = worklist.poll();
            List<EObject> scope = new ArrayList<>();
            scope.add(element);
            TreeIterator<EObject> it = element.eAllContents();
            while (it.hasNext()) {
                scope.add(it.next());
            }
            for (EObject obj : scope) {
                String called = candidates.contains(obj) ? null : functionName(obj);
                if (called != null) {
                    for (EObject proto : prototypesByName.getOrDefault(called, Collections.emptyList())) {
                        if (kept.add(proto)) {
                            worklist.add(proto);
                        }
                    }
                }
                for (EObject target : referencedBy(obj)) {
                    if (candidates.contains(target) && kept.add(target)) {
                        worklist.add(target);
                    }
                }
            }
        }

        if (!repointReferences(pkg, candidates, kept)) {
            return false;
        }

        Map<String, Integer> removedCounts = new LinkedHashMap<>();
        for (String featureName : PRUNABLE) {
            EList<EObject> list = featureList(pkg, featureName);
            if (list == null) {
                continue;
            }
            List<EObject> removed = new ArrayList<>();
            for (EObject obj : list) {
                if (!kept.contains(obj)) {
                    removed.add(obj);
                }
            }
            list.removeAll(removed);
            removedCounts.put(featureName, removed.size());
            if (verbose) {
                for (EObject obj : removed) {
                    System.out.println("  removed " + featureName + ": " + label(obj));
                }
            }
        }

        StringBuilder summary = new StringBuilder("Pruned package " + label(pkg) + " from " + rootName + ":");
        for (Map.Entry<String, Integer> e : removedCounts.entrySet()) {
            summary.append(" ").append(e.getKey()).append("=").append(e.getValue());
        }
        System.out.println(summary);
        return true;
    }

    public static void main(String[] args) {
        if (!parseArgs(args)) {
            usage();
            System.exit(1);
        }
        try {
            ResourceSet rs = new ResourceSetImpl();
            rs.getResourceFactoryRegistry().getExtensionToFactoryMap().put("ecore", new EcoreResourceFactoryImpl());
            rs.getResourceFactoryRegistry().getExtensionToFactoryMap().put("xmi", new XMIResourceFactoryImpl());

            Resource mm = rs.getResource(fileUri(metamodelPath), true);
            for (EObject obj : mm.getContents()) {
                if (obj instanceof EPackage) {
                    registerPackage(rs, (EPackage) obj);
                }
            }

            Resource model = rs.getResource(fileUri(inputPath), true);
            boolean found = false;
            for (EObject obj : model.getContents()) {
                if (obj.eClass().getName().equals("BipPackage")) {
                    found = true;
                    if (!prune(obj)) {
                        System.exit(1);
                    }
                }
            }
            if (!found) {
                System.err.println("error, " + inputPath + " does not contain any BipPackage...");
                System.exit(1);
            }

            model.setURI(fileUri(outputPath));
            model.save(Collections.emptyMap());
        } catch (Exception e) {
            e.printStackTrace();
            System.exit(1);
        }
    }
}
